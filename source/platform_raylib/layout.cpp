#include "platform_raylib/layout.h"

#include <algorithm>

#include "platform/render.h"

namespace platform::rl {

bool gPanelOpen = true;
bool gTouchUi = false;
bool gHeld[kVButtonCount] = {};
Vector2 gStickKnob = {0.0f, 0.0f};

namespace {

void placeTouchControls(Layout& l, Rectangle area) {
    // Stick on the left half, ABXY diamond on the right (Nintendo layout:
    // A east, B south, X north, Y west). Shoulders + START/SELECT sit in a
    // strip along the top of the area.
    float strip = std::min(area.height * 0.16f, 44.0f);
    Rectangle pad = {area.x, area.y + strip, area.width, area.height - strip};

    float r = std::min(pad.height * 0.36f, area.width * 0.2f);
    l.stickRadius = r;
    l.stickCenter = {pad.x + area.width * 0.24f, pad.y + pad.height * 0.5f};

    float br = std::min(pad.height * 0.12f, area.width * 0.065f);
    Vector2 c = {pad.x + area.width * 0.76f, pad.y + pad.height * 0.5f};
    float d = br * 2.1f;
    auto btn = [&](float cx, float cy) { return Rectangle{cx - br, cy - br, br * 2, br * 2}; };
    l.buttons[kVA] = btn(c.x + d, c.y);
    l.buttons[kVB] = btn(c.x, c.y + d);
    l.buttons[kVX] = btn(c.x, c.y - d);
    l.buttons[kVY] = btn(c.x - d, c.y);

    float sw = std::min(area.width * 0.18f, 96.0f);
    float sh = strip * 0.8f;
    float sy = area.y + strip * 0.1f;
    l.buttons[kVL] = {area.x + 8.0f, sy, sw, sh};
    l.buttons[kVR] = {area.x + area.width - sw - 8.0f, sy, sw, sh};
    float mw = std::min(area.width * 0.16f, 80.0f);
    float mid = area.x + area.width * 0.5f;
    l.buttons[kVSelect] = {mid - mw - 6.0f, sy, mw, sh};
    l.buttons[kVStart] = {mid + 6.0f, sy, mw, sh};
    l.buttons[kVBag] = {0, 0, 0, 0};
}

} // namespace

Layout computeLayout(int width, int height) {
    Layout l;
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    l.touchUi = gTouchUi;
    l.portrait = H > W * 1.05f;

    if (l.portrait) {
        float topH = W * kTopH / kTopW;
        float bottomScale = W / kBottomW;
        // Keep at least ~30% of the height for the thumbs when touch is on.
        float maxBottomH = H - topH - (l.touchUi ? H * 0.3f : 0.0f);
        if (bottomScale * kBottomH > maxBottomH) bottomScale = std::max(0.5f, maxBottomH / kBottomH);
        float bw = kBottomW * bottomScale;
        float bh = kBottomH * bottomScale;
        l.top = {0, 0, W, topH};
        l.bottom = {(W - bw) * 0.5f, topH, bw, bh};
        l.showBottom = true;
        if (l.touchUi) placeTouchControls(l, {0, topH + bh, W, H - topH - bh});
        return l;
    }

    l.showBottom = gPanelOpen;
    // World : panel = 1 : 0.75 scale, side by side.
    float span = l.showBottom ? kTopW + kBottomW * 0.75f : kTopW;
    float s = std::min(W / span, H / kTopH);
    float tw = kTopW * s, th = kTopH * s;
    float x0 = (W - span * s) * 0.5f;
    l.top = {x0, (H - th) * 0.5f, tw, th};
    if (l.showBottom) {
        float bw = kBottomW * s * 0.75f, bh = kBottomH * s * 0.75f;
        l.bottom = {x0 + tw, (H - bh) * 0.5f, bw, bh};
    }
    if (l.touchUi) {
        // Overlay the lower half of the window.
        placeTouchControls(l, {0, H * 0.45f, W, H * 0.55f});
        float bs = std::min(W, H) * 0.12f;
        l.buttons[kVBag] = {W - bs - 8.0f, 8.0f, bs, bs * 0.7f};
    }
    return l;
}

bool windowToBottom(const Layout& l, Vector2 p, float* outX, float* outY) {
    if (!l.showBottom) return false;
    if (!CheckCollisionPointRec(p, l.bottom)) return false;
    *outX = (p.x - l.bottom.x) * kBottomW / l.bottom.width;
    *outY = (p.y - l.bottom.y) * kBottomH / l.bottom.height;
    return true;
}

} // namespace platform::rl
