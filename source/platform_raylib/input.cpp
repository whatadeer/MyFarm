// raylib backend for platform::pollInput - keyboard, gamepad, mouse and
// multi-touch folded into the same InputState the 3DS fills.
//
// Keyboard (defaults; Settings > Controls rebinds them):
//            WASD move (arrows always work), Shift sprints
//            Space = A (use)   F = B (dig, back)   C / V = X / Y
//            Tab = next panel tab (Shift+Tab previous)   E = show/hide panel
//            Q = drop   1-6 = tool bar, 7/8/9/0 = first bag slots
//            Enter / Esc = START   F2 = SELECT (screenshot)   F11 = fullscreen
// Mouse:     left click on the world = use toward the cursor, right click =
//            dig; clicks on the panel/menus pick things; wheel = hotbar
// Gamepad:   left stick (rim = sprint) / d-pad, south = A, east = B,
//            north = X, west = Y, bumpers = L/R, triggers = hotbar,
//            start/back = START/SELECT
// Touch:     virtual stick + buttons (see layout.h); taps on the panel
#include "platform/input.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include <raylib.h>

#include "platform/system.h"
#include "platform_raylib/layout.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace platform {

namespace {

bool gPrevHeld[rl::kVButtonCount] = {};
constexpr int kNoPointer = -1000;
int gStickTouchId = kNoPointer;
InputDevice gLastDevice = InputDevice::Keyboard;
bool gDeviceSet = false;

constexpr int kActionCount = static_cast<int>(Action::Count);
constexpr int kDefaultKeys[kActionCount] = {
    KEY_W, KEY_S, KEY_A, KEY_D, KEY_LEFT_SHIFT,
    KEY_SPACE, KEY_F, KEY_C, KEY_V, KEY_TAB, KEY_E, KEY_Q, KEY_F2,
};
int gKeys[kActionCount] = {
    KEY_W, KEY_S, KEY_A, KEY_D, KEY_LEFT_SHIFT,
    KEY_SPACE, KEY_F, KEY_C, KEY_V, KEY_TAB, KEY_E, KEY_Q, KEY_F2,
};
int gRebinding = -1; // action waiting for a key, or -1

int key(Action a) { return gKeys[static_cast<int>(a)]; }

// Keys that can't be bound: they have fixed jobs.
bool reservedKey(int k) {
    return k == KEY_ESCAPE || k == KEY_ENTER || k == KEY_KP_ENTER || k == KEY_F11 ||
           (k >= KEY_ZERO && k <= KEY_NINE) || k == KEY_UP || k == KEY_DOWN || k == KEY_LEFT ||
           k == KEY_RIGHT;
}

const char* keyLabel(int k) {
    static char buf[4];
    switch (k) {
        case KEY_SPACE: return "Space";
        case KEY_TAB: return "Tab";
        case KEY_LEFT_SHIFT: return "Shift";
        case KEY_RIGHT_SHIFT: return "RShift";
        case KEY_LEFT_CONTROL: return "Ctrl";
        case KEY_RIGHT_CONTROL: return "RCtrl";
        case KEY_LEFT_ALT: return "Alt";
        case KEY_RIGHT_ALT: return "RAlt";
        case KEY_BACKSPACE: return "Bksp";
        case KEY_CAPS_LOCK: return "Caps";
        case KEY_INSERT: return "Ins";
        case KEY_DELETE: return "Del";
        case KEY_HOME: return "Home";
        case KEY_END: return "End";
        case KEY_PAGE_UP: return "PgUp";
        case KEY_PAGE_DOWN: return "PgDn";
        default: break;
    }
    if (k >= KEY_F1 && k <= KEY_F12) {
        static char fb[4];
        std::snprintf(fb, sizeof(fb), "F%d", k - KEY_F1 + 1);
        return fb;
    }
    if (k >= KEY_KP_0 && k <= KEY_KP_9) {
        static char kb[5];
        std::snprintf(kb, sizeof(kb), "Num%d", k - KEY_KP_0);
        return kb;
    }
    if (k > 32 && k < 127) {
        buf[0] = static_cast<char>(k);
        buf[1] = 0;
        return buf;
    }
    return "?";
}

// Mouse presses since the last call: window point + button (0 left, 2
// right). On the web the page shell queues them (skipping the fake mouse
// events browsers send after a touch); on desktop raylib reports them.
struct Click {
    Vector2 p;
    int button;
};
std::vector<Click> takeQueuedClicks() {
    std::vector<Click> out;
#if defined(__EMSCRIPTEN__)
    int n = EM_ASM_INT({ return (Module.pendingClicks || []).length / 3; });
    for (int i = 0; i < n; i++) {
        float x = static_cast<float>(EM_ASM_DOUBLE({ return Module.pendingClicks[$0 * 3]; }, i));
        float y = static_cast<float>(EM_ASM_DOUBLE({ return Module.pendingClicks[$0 * 3 + 1]; }, i));
        int b = EM_ASM_INT({ return Module.pendingClicks[$0 * 3 + 2]; }, i);
        out.push_back({{x, y}, b});
    }
    if (n) EM_ASM({ Module.pendingClicks.length = 0; });
#else
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) out.push_back({GetMousePosition(), 0});
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) out.push_back({GetMousePosition(), 2});
#endif
    return out;
}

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
    std::vector<Click> clicks = takeQueuedClicks();

    // Settings > Controls is waiting for a key: the next one is the
    // binding, and nothing else this frame counts as input.
    if (gRebinding >= 0) {
        for (int k = 1; k < 512; k++) {
            if (!gQueuedKey[k]) continue;
            if (k == KEY_ESCAPE) {
                gRebinding = -1;
                break;
            }
            if (reservedKey(k)) continue;
            for (int i = 0; i < kActionCount; i++)
                if (gKeys[i] == k) gKeys[i] = gKeys[gRebinding]; // swap
            gKeys[gRebinding] = k;
            gRebinding = -1;
            saveSettings();
            break;
        }
        *wasTouching = false;
        return s;
    }

    bool anyKey = false;
    for (bool k : gQueuedKey) anyKey |= k;
    if (anyKey || GetMouseWheelMove() != 0.0f || !clicks.empty()) gLastDevice = InputDevice::Keyboard;
    if (GetTouchPointCount() > 0) gLastDevice = InputDevice::Touch;

    bool up = IsKeyDown(key(Action::MoveUp)) || IsKeyDown(KEY_UP);
    bool down = IsKeyDown(key(Action::MoveDown)) || IsKeyDown(KEY_DOWN);
    bool left = IsKeyDown(key(Action::MoveLeft)) || IsKeyDown(KEY_LEFT);
    bool right = IsKeyDown(key(Action::MoveRight)) || IsKeyDown(KEY_RIGHT);
    if (up) s.move = MoveDir::Up;
    else if (down) s.move = MoveDir::Down;
    else if (left) s.move = MoveDir::Left;
    else if (right) s.move = MoveDir::Right;
    if (s.move != MoveDir::None) s.moveMag = IsKeyDown(key(Action::Sprint)) ? 1.0f : 0.6f;

    bool shift = anyKeyDown({KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT});
    s.upPressed = keyPressed(key(Action::MoveUp)) || keyPressed(KEY_UP);
    s.downPressed = keyPressed(key(Action::MoveDown)) || keyPressed(KEY_DOWN);
    s.leftPressed = keyPressed(key(Action::MoveLeft)) || keyPressed(KEY_LEFT);
    s.rightPressed = keyPressed(key(Action::MoveRight)) || keyPressed(KEY_RIGHT);
    s.actionPressed = keyPressed(key(Action::Use));
    s.cancelPressed = keyPressed(key(Action::Dig));
    s.xPressed = keyPressed(key(Action::BuildPrev));
    s.yPressed = keyPressed(key(Action::BuildNext));
    if (keyPressed(key(Action::NextTab))) (shift ? s.lPressed : s.rPressed) = true;
    s.dropPressed = keyPressed(key(Action::Drop));
    s.menuPressed = anyKeyPressed({KEY_ENTER, KEY_KP_ENTER, KEY_ESCAPE});
    s.selectPressed = keyPressed(key(Action::Screenshot));
    if (keyPressed(KEY_F11)) rl::toggleFullscreen();
    if (keyPressed(key(Action::ToggleBag))) rl::gPanelOpen = !rl::gPanelOpen;
    for (int i = 0; i < 9; i++)
        if (keyPressed(KEY_ONE + i)) s.hotbarSlot = i;
    if (keyPressed(KEY_ZERO)) s.hotbarSlot = 9;
    float wheel = GetMouseWheelMove();
    if (wheel > 0.0f) s.hotbarStep = -1;
    else if (wheel < 0.0f) s.hotbarStep = 1;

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
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2)) s.hotbarStep = -1;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_2)) s.hotbarStep = 1;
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

    // Mouse clicks on the world view (not on a touch button or the panel)
    // aim the farmer's A/B at the cursor.
    for (const Click& c : clicks) {
        if (s.worldClick != 0 || !CheckCollisionPointRec(c.p, layout.top)) continue;
        bool onButton = false;
        if (layout.touchUi)
            for (int b = 0; b < rl::kVButtonCount; b++)
                if (layout.buttons[b].width > 0 && CheckCollisionPointRec(c.p, layout.buttons[b])) onButton = true;
        if (onButton) continue;
        s.worldClick = c.button == 2 ? 2 : 1;
        s.worldX = (c.p.x - layout.top.x) * layout.viewW / layout.top.width;
        s.worldY = (c.p.y - layout.top.y) * layout.viewH / layout.top.height;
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
        case Button::A: return keyLabel(key(Action::Use));
        case Button::B: return keyLabel(key(Action::Dig));
        case Button::X: return keyLabel(key(Action::BuildPrev));
        case Button::Y: return keyLabel(key(Action::BuildNext));
        case Button::L:
        case Button::R: return keyLabel(key(Action::NextTab));
    }
    return "";
}

const char* actionName(Action a) {
    static const char* kNames[kActionCount] = {
        "Move up", "Move down", "Move left", "Move right", "Sprint",
        "Use / interact", "Dig / back", "Build: previous", "Build: next",
        "Next panel tab", "Show/hide panel", "Drop item", "Screenshot",
    };
    int i = static_cast<int>(a);
    return i >= 0 && i < kActionCount ? kNames[i] : "";
}

const char* actionKeyLabel(Action a) { return keyLabel(key(a)); }

int actionKey(Action a) { return key(a); }

void setActionKey(Action a, int k) {
    int i = static_cast<int>(a);
    if (i >= 0 && i < kActionCount && k > 0 && k < 512 && !reservedKey(k)) gKeys[i] = k;
}

void resetBindings() {
    for (int i = 0; i < kActionCount; i++) gKeys[i] = kDefaultKeys[i];
    saveSettings();
}

void beginRebind(Action a) { gRebinding = static_cast<int>(a); }

bool rebindActive() { return gRebinding >= 0; }

} // namespace platform
