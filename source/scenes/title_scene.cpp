#include "scenes/title_scene.h"

#include "atlas.h"
#include "core/clock.h"
#include "platform/audio.h"
#include "platform/input.h"
#include "platform/log.h"
#include "platform/save_io.h"
#include "scenes/scene_manager.h"
#include "scenes/world_scene.h"

namespace scenes {

TitleScene::TitleScene(core::GameState** gameStateSlot, WorldScene* worldScene, SceneManager* manager)
    : gameStateSlot_(gameStateSlot), worldScene_(worldScene), manager_(manager), loadedState_(0) {}

namespace {

// Laid out for 400x240, centered in whatever size the view is.
float originX() { return (platform::topW() - 400.0f) / 2.0f; }
float originY() { return (platform::topH() - 240.0f) / 2.0f; }

constexpr float kRowX = 150.0f;
constexpr float kRowY = 158.0f; // first menu row, in the 400x240 layout
constexpr float kRowH = 25.0f;

// Which menu row a click/tap at view (x, y) landed on, or -1.
int rowAt(float x, float y, int rows) {
    float rx = x - originX(), ry = y - originY() - kRowY;
    if (rx < kRowX - 40.0f || rx > kRowX + 160.0f || ry < -4.0f) return -1;
    int r = static_cast<int>(ry / kRowH);
    return r < rows ? r : -1;
}

const char* startHint() {
    switch (platform::lastInputDevice()) {
        case platform::InputDevice::Touch: return "Tap to choose";
        case platform::InputDevice::Gamepad: return "A: choose    Up/Down: move";
        case platform::InputDevice::Keyboard: break;
    }
    return "Enter / Space: choose    W/S: move";
}

} // namespace

void TitleScene::onEnter() {
    hasSave_ = platform::loadFromDisk(&loadedState_);
    LOG("title onEnter: hasSave=%d", hasSave_ ? 1 : 0);
    selection_ = hasSave_ ? 1 : 0;
    confirmNew_ = false;
    platform::setMusicMood(core::Mood::Happy);
}

void TitleScene::update(float /*dt*/, const platform::InputState& input) {
    int& sel = confirmNew_ ? confirmSel_ : selection_;
    int rows = confirmNew_ ? 2 : (hasSave_ ? 2 : 1);
    if (rows > 1 && (input.upPressed || input.downPressed)) {
        sel = 1 - sel;
        platform::playSfx(platform::Sfx::Ui);
    }
    if (confirmNew_ && input.cancelPressed) {
        confirmNew_ = false;
        return;
    }
    if (input.viewTapped) {
        int r = rowAt(input.viewX, input.viewY, rows);
        if (r >= 0) {
            sel = r;
            activate(r);
            return;
        }
    }
    if (input.confirmPressed || input.menuPressed) activate(sel);
}

void TitleScene::activate(int row) {
    if (confirmNew_) {
        confirmNew_ = false;
        if (row == 1) startNewGame();
        return;
    }
    if (row == 1 && hasSave_) {
        continueGame();
    } else if (hasSave_) {
        // Starting over would replace the farm on disk at the next save.
        confirmNew_ = true;
        confirmSel_ = 0;
        platform::playSfx(platform::Sfx::Deny);
    } else {
        startNewGame();
    }
}

void TitleScene::startNewGame() {
    uint32_t seed = static_cast<uint32_t>(core::nowSeconds());
    LOG("startNewGame: seed=%lu", (unsigned long)seed);
    // The farm being replaced (if any) is kept as save.bak.
    platform::backupBeforeNextSave();
    delete *gameStateSlot_;
    *gameStateSlot_ = new core::GameState(core::GameState::newGame(seed));
    worldScene_->setState(*gameStateSlot_);
    manager_->switchTo(worldScene_);
    LOG("startNewGame: switched to world scene");
}

void TitleScene::continueGame() {
    LOG("continueGame");
    delete *gameStateSlot_;
    *gameStateSlot_ = new core::GameState(std::move(loadedState_));
    worldScene_->setState(*gameStateSlot_);
    manager_->switchTo(worldScene_);
    LOG("continueGame: switched to world scene");
}

void TitleScene::draw(const platform::Renderer& renderer) const {
    const uint32_t kPick = platform::rgba(0xFF, 0xE8, 0x80, 0xFF);
    const uint32_t kIdle = platform::rgba(0xFF, 0xFF, 0xFF, 0xFF);
    const uint32_t kDim = platform::rgba(0xB8, 0xC0, 0xA8, 0xFF);
    for (int eye = 0; eye < renderer.eyeCount(); eye++) {
        renderer.beginTop(eye, platform::rgba(0x1a, 0x2a, 0x14, 0xFF));
        const float ox = originX();
        const float oy = originY();
        renderer.drawSprite(atlas_prop_tree_idx, ox + 40.0f, oy + 30.0f, 0.6f, eye, 3.0f);
        renderer.drawSprite(atlas_crop_wheat_3_idx, ox + 320.0f, oy + 90.0f, 0.4f, eye, 3.0f);
        renderer.drawSprite(atlas_player_down_0_idx, ox + 180.0f, oy + 60.0f, 0.5f, eye, 3.0f);
        renderer.drawText("MyFarm", ox + 140.0f, oy + 20.0f, 0.2f, eye, 1.0f, kIdle);

        auto row = [&](int i, const char* text, bool picked) {
            float y = oy + kRowY + i * kRowH;
            if (picked) renderer.drawText(">", ox + kRowX - 18.0f, y, 0.2f, eye, 0.7f, kPick);
            renderer.drawText(text, ox + kRowX, y, 0.2f, eye, 0.7f, picked ? kPick : kIdle);
        };
        if (confirmNew_) {
            renderer.drawText("Start over? Your farm will be replaced.", ox + 70.0f, oy + kRowY - 26.0f, 0.2f, eye,
                              0.5f, kDim);
            row(0, "Keep my farm", confirmSel_ == 0);
            row(1, "Start over", confirmSel_ == 1);
        } else {
            row(0, "New Game", selection_ == 0);
            if (hasSave_) row(1, "Continue", selection_ == 1);
        }
        renderer.drawText(startHint(), ox + 110.0f, oy + 222.0f, 0.2f, eye, 0.42f, kDim);
    }

    renderer.beginBottom(platform::rgba(0x14, 0x1e, 0x10, 0xFF));
}

} // namespace scenes
