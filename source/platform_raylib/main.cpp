// Entry point for the raylib build (web via Emscripten, or native desktop).
// Mirrors source/main.cpp (the 3DS one): same scenes, same game state - only
// the loop driver differs. Updates run on a fixed 60Hz step like the 3DS
// LCD, so 120Hz phones and slow frames play at the same speed.
#include <raylib.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#include "core/game_state.h"
#include "platform/audio.h"
#include "platform/input.h"
#include "platform/log.h"
#include "platform/render.h"
#include "platform/save_io.h"
#include "platform/system.h"
#include "platform_raylib/layout.h"
#include "scenes/scene_manager.h"
#include "scenes/title_scene.h"
#include "scenes/world_scene.h"

namespace {

constexpr float kStep = 1.0f / 60.0f;

struct App {
    platform::Renderer renderer;
    core::GameState* gameState = nullptr;
    scenes::SceneManager sceneManager;
    scenes::WorldScene worldScene;
    scenes::TitleScene titleScene{&gameState, &worldScene, &sceneManager};
    bool wasTouching = false;
    float accumulator = 0.0f;
    platform::InputState pending; // presses not yet seen by an update step
};

// ORs this frame's one-shot presses (and the tap that goes with a touch
// edge) into `pending`.
void mergePresses(platform::InputState* pending, const platform::InputState& in) {
    pending->upPressed |= in.upPressed;
    pending->downPressed |= in.downPressed;
    pending->leftPressed |= in.leftPressed;
    pending->rightPressed |= in.rightPressed;
    if (in.hotbarSlot >= 0) pending->hotbarSlot = in.hotbarSlot;
    if (in.hotbarStep != 0) pending->hotbarStep = in.hotbarStep;
    pending->dropPressed |= in.dropPressed;
    if (in.worldClick != 0) {
        pending->worldClick = in.worldClick;
        pending->worldX = in.worldX;
        pending->worldY = in.worldY;
    }
    if (in.viewTapped) {
        pending->viewTapped = true;
        pending->viewX = in.viewX;
        pending->viewY = in.viewY;
    }
    pending->actionPressed |= in.actionPressed;
    pending->confirmPressed |= in.confirmPressed;
    pending->cancelPressed |= in.cancelPressed;
    pending->menuPressed |= in.menuPressed;
    pending->lPressed |= in.lPressed;
    pending->rPressed |= in.rPressed;
    pending->xPressed |= in.xPressed;
    pending->yPressed |= in.yPressed;
    pending->selectPressed |= in.selectPressed;
    if (in.touchTapped) {
        pending->touchTapped = true;
        pending->touchX = in.touchX;
        pending->touchY = in.touchY;
    }
}

// The held state (movement, touch position) from `held`, presses from `presses`.
platform::InputState withPresses(const platform::InputState& held, const platform::InputState& presses) {
    platform::InputState out = presses;
    out.move = held.move;
    out.moveMag = held.moveMag;
    out.touching = held.touching || presses.touchTapped;
    if (!presses.touchTapped) {
        out.touchX = held.touchX;
        out.touchY = held.touchY;
    }
    return out;
}

App* gApp = nullptr;

void frame(void*) {
    App& app = *gApp;
#if defined(__EMSCRIPTEN__)
    // Follow the page: rotation, resizing, the iOS toolbar coming and going.
    int w = EM_ASM_INT({ return document.getElementById('game').clientWidth; });
    int h = EM_ASM_INT({ return document.getElementById('game').clientHeight; });
    if (w > 0 && h > 0 && (w != GetScreenWidth() || h != GetScreenHeight())) SetWindowSize(w, h);
#endif
    platform::InputState input = platform::pollInput(&app.wasTouching);
    // A frame can run zero fixed steps (frame time a hair under 1/60s), so
    // one-shot presses wait in `pending` until a step actually consumes them.
    mergePresses(&app.pending, input);
    input = withPresses(input, app.pending);

    app.accumulator += GetFrameTime();
    if (app.accumulator > kStep * 4) app.accumulator = kStep * 4; // tab was asleep
    while (app.accumulator >= kStep) {
        app.sceneManager.update(kStep, input);
        app.accumulator -= kStep;
        // Presses are one-shot: only the first catch-up step sees them.
        app.pending = platform::InputState{};
        input = withPresses(input, app.pending);
    }
    platform::updateMusic();

    // Pause menu > Save & Quit to Title, or an imported save.
    bool saveFirst = true;
    if (app.worldScene.takeQuitRequest(&saveFirst)) {
        if (saveFirst && app.gameState) platform::saveToDisk(*app.gameState);
        app.worldScene.setState(nullptr);
        delete app.gameState;
        app.gameState = nullptr;
        app.sceneManager.switchTo(&app.titleScene);
    }

    app.renderer.beginFrame();
    app.sceneManager.draw(app.renderer);
    app.renderer.endFrame();
}

} // namespace

namespace platform::rl {
// For dev_console.cpp: the running game, or null on the title screen.
core::GameState* devState() { return gApp ? gApp->gameState : nullptr; }
} // namespace platform::rl

// Called from web/shell.html when the page is hidden or closed - the web's
// equivalent of the 3DS's HOME-menu autosave.
extern "C" void myfarm_autosave() {
    if (gApp && gApp->gameState) platform::saveToDisk(*gApp->gameState);
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "MyFarm");
    SetExitKey(KEY_NULL); // Esc is START, not quit
    SetTargetFPS(60);

#if defined(__EMSCRIPTEN__)
    platform::rl::gTouchUi = EM_ASM_INT({ return ('ontouchstart' in window) || navigator.maxTouchPoints > 0; }) != 0;
#endif
    platform::rl::gPanelOpen = true;

    static App app;
    gApp = &app;
    if (!app.renderer.init()) {
        LOG("renderer init failed - missing assets/atlas.png?");
        CloseWindow();
        return 1;
    }
    platform::audioInit();
    platform::loadSettings();
    app.sceneManager.switchTo(&app.titleScene);

#if defined(__EMSCRIPTEN__)
    emscripten_set_main_loop_arg(frame, nullptr, 0, 1);
#else
    while (!WindowShouldClose()) frame(nullptr);
    myfarm_autosave();
    platform::audioShutdown();
    app.renderer.shutdown();
    CloseWindow();
#endif
    return 0;
}
