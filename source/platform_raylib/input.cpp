// raylib backend for platform::pollInput - keyboard, gamepad, mouse and
// multi-touch folded into the same InputState the 3DS fills.
//
// Keyboard:  WASD / arrows move (walk), hold Shift to sprint
//            E / Space / Z / J = A (use)      F / X / K = B (dig, back)
//            C / U = X     V / I = Y     Q = L     R = R
//            1-6 = pick a tool-bar slot    Enter / Esc = START
//            F2 = SELECT (screenshot)      F11 = fullscreen
//            Tab = show/hide the side panel (landscape)
// Gamepad:   left stick (rim = sprint) / d-pad, south = A, east = B,
//            north = X, west = Y, bumpers = L/R, start/back = START/SELECT
// Mouse:     clicks on the panel are touch taps (inventory, chests,
//            crafting); clicks on the world view pick menu entries; the
//            wheel steps through what's equipped
// Touch:     virtual stick + buttons (see layout.h); taps on the panel
#include "platform/input.h"

#include <cmath>
#include <cstring>
#include <initializer_list>
#include <vector>

#include <raylib.h>

#include "platform_raylib/layout.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace platform {

namespace {

bool gPrevHeld[rl::kVButtonCount] = {};
constexpr int kNoPointer = -1000;
int gStickTouchId = kNoPointer;
bool gPrevTabKey = false;
InputDevice gLastDevice = InputDevice::Keyboard;
bool gDeviceSet = false;

bool anyKeyDown(std::initializer_list<int> keys) {
    for (int k : keys)
        if (IsKeyDown(k)) return true;
    return false;
}
// Keys pressed since last frame, from raylib's press queue - unlike
// IsKeyPressed this still sees a key that went down AND up between two
// frames (a quick tap on a slow device).
bool gQueuedKey[512] = {};

void drainKeyQueue() {
    std::memset(gQueuedKey, 0, sizeof(gQueuedKey));
    for (int k = GetKeyPressed(); k != 0; k = GetKeyPressed())
        if (k > 0 && k < 512) gQueuedKey[k] = true;
}

bool keyPressed(int k) { return IsKeyPressed(k) || (k > 0 && k < 512 && gQueuedKey[k]); }

bool anyKeyPressed(std::initializer_list<int> keys) {
    for (int k : keys)
        if (keyPressed(k)) return true;
    return false;
}

// Window-space points of every touchstart/mousedown since the last call.
std::vector<Vector2> takeQueuedTaps() {
    std::vector<Vector2> out;
#if defined(__EMSCRIPTEN__)
    int n = EM_ASM_INT({ return (Module.pendingTaps || []).length / 2; });
    for (int i = 0; i < n; i++) {
        float x = static_cast<float>(EM_ASM_DOUBLE({ return Module.pendingTaps[$0 * 2]; }, i));
        float y = static_cast<float>(EM_ASM_DOUBLE({ return Module.pendingTaps[$0 * 2 + 1]; }, i));
        out.push_back({x, y});
    }
    if (n) EM_ASM({ Module.pendingTaps.length = 0; });
#else
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) out.push_back(GetMousePosition());
#endif
    return out;
}

MoveDir dirFromVector(float dx, float dy) {
    if (std::fabs(dx) > std::fabs(dy)) return dx > 0 ? MoveDir::Right : MoveDir::Left;
    return dy > 0 ? MoveDir::Down : MoveDir::Up;
}

} // namespace

InputState pollInput(bool* wasTouching) {
    InputState s;
    rl::Layout layout = rl::computeLayout(GetScreenWidth(), GetScreenHeight());

    // --- Keyboard -------------------------------------------------------
    if (!gDeviceSet) {
        gLastDevice = rl::gTouchUi ? InputDevice::Touch : InputDevice::Keyboard;
        gDeviceSet = true;
    }
    drainKeyQueue();
    bool anyKey = false;
    for (bool k : gQueuedKey) anyKey |= k;
    if (anyKey || GetMouseWheelMove() != 0.0f ||
        (GetTouchPointCount() == 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))
        gLastDevice = InputDevice::Keyboard;
    if (GetTouchPointCount() > 0) gLastDevice = InputDevice::Touch;
    bool up = anyKeyDown({KEY_W, KEY_UP}), down = anyKeyDown({KEY_S, KEY_DOWN});
    bool left = anyKeyDown({KEY_A, KEY_LEFT}), right = anyKeyDown({KEY_D, KEY_RIGHT});
    if (up) s.move = MoveDir::Up;
    else if (down) s.move = MoveDir::Down;
    else if (left) s.move = MoveDir::Left;
    else if (right) s.move = MoveDir::Right;
    if (s.move != MoveDir::None) s.moveMag = anyKeyDown({KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT}) ? 1.0f : 0.6f;

    s.upPressed = anyKeyPressed({KEY_W, KEY_UP});
    s.downPressed = anyKeyPressed({KEY_S, KEY_DOWN});
    s.leftPressed = anyKeyPressed({KEY_A, KEY_LEFT});
    s.rightPressed = anyKeyPressed({KEY_D, KEY_RIGHT});
    s.actionPressed = anyKeyPressed({KEY_E, KEY_SPACE, KEY_Z, KEY_J});
    s.cancelPressed = anyKeyPressed({KEY_F, KEY_X, KEY_K});
    s.xPressed = anyKeyPressed({KEY_C, KEY_U});
    s.yPressed = anyKeyPressed({KEY_V, KEY_I});
    s.lPressed = keyPressed(KEY_Q);
    s.rPressed = keyPressed(KEY_R);
    s.menuPressed = anyKeyPressed({KEY_ENTER, KEY_KP_ENTER, KEY_ESCAPE});
    s.selectPressed = keyPressed(KEY_F2);
    if (keyPressed(KEY_F11)) rl::toggleFullscreen();
    for (int i = 0; i < 6; i++)
        if (keyPressed(KEY_ONE + i)) s.hotbarSlot = i;
    float wheel = GetMouseWheelMove();
    if (wheel > 0.0f) s.hotbarStep = -1;
    else if (wheel < 0.0f) s.hotbarStep = 1;
    bool tabKey = IsKeyDown(KEY_TAB);
    if (tabKey && !gPrevTabKey) rl::gPanelOpen = !rl::gPanelOpen;
    gPrevTabKey = tabKey;

    // --- Gamepad --------------------------------------------------------
    if (IsGamepadAvailable(0)) {
        float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
        float ay = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        float mag = std::sqrt(ax * ax + ay * ay);
        if (s.move == MoveDir::None) {
            if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) s.move = MoveDir::Up;
            else if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) s.move = MoveDir::Down;
            else if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) s.move = MoveDir::Left;
            else if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) s.move = MoveDir::Right;
            if (s.move != MoveDir::None) s.moveMag = 0.6f;
            else if (mag > 0.25f) {
                s.move = dirFromVector(ax, ay);
                s.moveMag = mag > 1.0f ? 1.0f : mag;
            }
        }
        for (int b = GAMEPAD_BUTTON_LEFT_FACE_UP; b <= GAMEPAD_BUTTON_RIGHT_THUMB; b++)
            if (IsGamepadButtonPressed(0, b)) gLastDevice = InputDevice::Gamepad;
        if (std::fabs(ax) > 0.5f || std::fabs(ay) > 0.5f) gLastDevice = InputDevice::Gamepad;
        s.leftPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
        s.rightPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
        s.upPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
        s.downPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
        s.actionPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        s.cancelPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        s.xPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP);
        s.yPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        s.lPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        s.rPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        s.menuPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT);
        s.selectPressed |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
    }

    // --- Pointer: touches, or the mouse when there are none ---------------
    bool held[rl::kVButtonCount] = {};
    bool panelTouch = false;
    float px = 0, py = 0;
    rl::gStickKnob = {0, 0};

    // Active pointers: every touch, or the mouse (as one more "finger")
    // while its button is down and no finger is.
    struct Pointer {
        int id;
        Vector2 p;
    };
    Pointer pointers[10];
    int count = 0;
    int touches = layout.touchUi ? GetTouchPointCount() : 0;
    for (int i = 0; i < touches && count < 10; i++) pointers[count++] = {GetTouchPointId(i), GetTouchPosition(i)};
    if (touches == 0 && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) pointers[count++] = {-2, GetMousePosition()};

    bool stickSeen = false;
    for (int i = 0; i < count; i++) {
        Vector2 p = pointers[i].p;
        int id = pointers[i].id;
        if (layout.touchUi) {
            float dx = p.x - layout.stickCenter.x, dy = p.y - layout.stickCenter.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            bool inStick = dist < layout.stickRadius * 1.3f;
            if (id == gStickTouchId || (gStickTouchId == kNoPointer && inStick)) {
                gStickTouchId = id;
                stickSeen = true;
                float r = layout.stickRadius;
                float k = dist > r ? r / dist : 1.0f;
                rl::gStickKnob = {dx * k, dy * k};
                if (dist > r * 0.2f && s.move == MoveDir::None) {
                    s.move = dirFromVector(dx, dy);
                    float mag = dist / r;
                    // The rim sprints, like the Circle Pad.
                    s.moveMag = mag >= 0.95f ? 1.0f : (mag < 0.6f ? 0.6f : mag);
                }
                continue;
            }
        }
        bool onButton = false;
        if (layout.touchUi) {
            for (int b = 0; b < rl::kVButtonCount; b++) {
                const Rectangle& r = layout.buttons[b];
                if (r.width > 0 && CheckCollisionPointRec(p, r)) {
                    held[b] = true;
                    onButton = true;
                }
            }
        }
        if (!onButton && !panelTouch && rl::windowToBottom(layout, p, &px, &py)) panelTouch = true;
    }
    if (!stickSeen) gStickTouchId = kNoPointer;

    // Taps that began AND ended between two frames never show up in the
    // polled state above - common for quick thumb taps and clicks. The page
    // shell queues every touchstart/mousedown (web/shell.html), so each one
    // still counts as one press here.
    bool tapped[rl::kVButtonCount] = {};
    bool panelTapped = false;
    float tapX = 0, tapY = 0;
    for (const Vector2& p : takeQueuedTaps()) {
        bool onButton = false;
        if (layout.touchUi) {
            for (int b = 0; b < rl::kVButtonCount; b++) {
                const Rectangle& r = layout.buttons[b];
                if (r.width > 0 && CheckCollisionPointRec(p, r)) {
                    tapped[b] = true;
                    onButton = true;
                }
            }
        }
        if (onButton) continue;
        if (!panelTapped && rl::windowToBottom(layout, p, &tapX, &tapY)) {
            panelTapped = true;
        } else if (!s.viewTapped && CheckCollisionPointRec(p, layout.top)) {
            s.viewTapped = true;
            s.viewX = (p.x - layout.top.x) * layout.viewW / layout.top.width;
            s.viewY = (p.y - layout.top.y) * layout.viewH / layout.top.height;
        }
    }

    auto edge = [&](int b) { return tapped[b] || (held[b] && !gPrevHeld[b]); };
    s.actionPressed |= edge(rl::kVA);
    s.cancelPressed |= edge(rl::kVB);
    s.xPressed |= edge(rl::kVX);
    s.yPressed |= edge(rl::kVY);
    s.lPressed |= edge(rl::kVL);
    s.rPressed |= edge(rl::kVR);
    s.menuPressed |= edge(rl::kVStart);
    s.selectPressed |= edge(rl::kVSelect);
    if (edge(rl::kVBag)) rl::gPanelOpen = !rl::gPanelOpen;
    for (int b = 0; b < rl::kVButtonCount; b++) {
        gPrevHeld[b] = held[b] || tapped[b];
        rl::gHeld[b] = held[b] || tapped[b];
    }

    s.confirmPressed = s.actionPressed;
    if (panelTapped && !panelTouch) {
        panelTouch = true;
        px = tapX;
        py = tapY;
        *wasTouching = false; // force the edge below
    }
    s.touching = panelTouch;
    s.touchTapped = panelTouch && (!*wasTouching || panelTapped);
    s.touchX = px;
    s.touchY = py;
    *wasTouching = panelTouch;
    return s;
}

InputDevice lastInputDevice() { return gLastDevice; }

const char* keyName(Button b) {
    switch (b) {
        case Button::A: return "E";
        case Button::B: return "F";
        case Button::X: return "C";
        case Button::Y: return "V";
        case Button::L: return "Q";
        case Button::R: return "R";
    }
    return "";
}

} // namespace platform
