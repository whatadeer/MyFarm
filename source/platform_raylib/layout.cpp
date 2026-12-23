#include "platform_raylib/layout.h"

#include <algorithm>
#include <cmath>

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

// Picks the world view's logical size for `area` (window pixels) and where
// it lands. Aims for ~300 logical rows (about nine tiles tall), kept
// between kMin* and kMax* in each direction; when the area's shape can't
// satisfy both, the view is letterboxed inside it.
void fitView(Layout& l, Rectangle area) {
    constexpr float kTargetRows = 300.0f;
    float lo = std::max(area.width / kMaxTopW, area.height / kMaxTopH); // zoomed out as far as allowed
    float hi = std::min(area.width / kMinTopW, area.height / kMinTopH); // zoomed in as far as needed
    float s = area.height / kTargetRows;
    if (lo <= hi) s = std::clamp(s, lo, hi);
    else s = hi;
    if (s <= 0.0f) s = 1.0f;
    float vw = std::clamp(std::floor(area.width / s), kMinTopW, kMaxTopW);
    float vh = std::clamp(std::floor(area.height / s), kMinTopH, kMaxTopH);
    l.viewW = vw;
    l.viewH = vh;
    float dw = vw * s, dh = vh * s;
    l.top = {area.x + (area.width - dw) * 0.5f, area.y + (area.height - dh) * 0.5f, dw, dh};
}

} // namespace

Layout computeLayout(int width, int height) {
    Layout l;
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    l.touchUi = gTouchUi;
    l.portrait = H > W * 1.05f;

    if (l.portrait) {
        // World view gets up to 3/4 of the width in height (never more than
        // half the window); the panel fills the width below it.
        float topH = std::min(W * 0.75f, H * 0.5f);
        float bottomScale = W / kBottomW;
        // Keep at least ~30% of the height for the thumbs when touch is on.
        float maxBottomH = H - topH - (l.touchUi ? H * 0.3f : 0.0f);
        if (bottomScale * kBottomH > maxBottomH) bottomScale = std::max(0.5f, maxBottomH / kBottomH);
        float bw = kBottomW * bottomScale;
        float bh = kBottomH * bottomScale;
        fitView(l, {0, 0, W, topH});
        l.bottom = {(W - bw) * 0.5f, topH, bw, bh};
        l.showBottom = true;
        if (l.touchUi) placeTouchControls(l, {0, topH + bh, W, H - topH - bh});
        return l;
    }

    l.showBottom = gPanelOpen;

    if (l.touchUi) {
        // Phone/tablet on its side. A column on the right holds, top to
        // bottom: SELECT/START/BAG, the panel, then the ABXY diamond, so no
        // button ever covers the panel. L and R sit in the world view's
        // top corners, the stick in its bottom-left.
        float strip = std::min(H * 0.11f, 40.0f);
        float bh = 0.0f, bw = 0.0f;
        if (l.showBottom) {
            float ps = std::min((H - strip) * 0.5f / kBottomH, W * 0.36f / kBottomW);
            bw = kBottomW * ps;
            bh = kBottomH * ps;
        }
        float abxyH = H - strip - bh;
        float br = std::min(abxyH * 0.16f, W * 0.045f);
        float colW = std::max(bw, br * 7.0f);
        float worldW = l.showBottom ? W - colW : W;
        float colX = W - colW;
        if (l.showBottom) l.bottom = {colX + (colW - bw) * 0.5f, strip, bw, bh};
        fitView(l, {0, 0, worldW, H});

        float sh = strip * 0.78f, sy = strip * 0.11f;
        float mw = std::min(colW * 0.3f, 80.0f);
        l.buttons[kVSelect] = {colX + 6.0f, sy, mw, sh};
        l.buttons[kVStart] = {colX + 12.0f + mw, sy, mw, sh};
        l.buttons[kVBag] = {W - mw - 6.0f, sy, mw, sh};

        float sw = std::min(worldW * 0.16f, 96.0f);
        l.buttons[kVL] = {8.0f, sy, sw, sh};
        l.buttons[kVR] = {worldW - sw - 8.0f, sy, sw, sh};

        float r = std::min(H * 0.22f, worldW * 0.16f);
        l.stickRadius = r;
        l.stickCenter = {r * 1.35f, H - r * 1.35f};

        Vector2 c = {colX + colW * 0.5f, H - std::max(abxyH, br * 7.0f) * 0.5f};
        if (c.y + br * 3.2f > H) c.y = H - br * 3.2f;
        float d = br * 2.1f;
        auto btn = [&](float cx, float cy) { return Rectangle{cx - br, cy - br, br * 2, br * 2}; };
        l.buttons[kVA] = btn(c.x + d, c.y);
        l.buttons[kVB] = btn(c.x, c.y + d);
        l.buttons[kVX] = btn(c.x, c.y - d);
        l.buttons[kVY] = btn(c.x - d, c.y);
        return l;
    }

    float worldW = W;
    if (l.showBottom) {
        // Panel docked on the right: at most a third of the width and 60%
        // of the height; the world view takes everything else.
        float ps = std::min(H * 0.6f / kBottomH, W * 0.33f / kBottomW);
        float bw = kBottomW * ps, bh = kBottomH * ps;
        worldW = W - bw;
        l.bottom = {worldW, (H - bh) * 0.5f, bw, bh};
    }
    fitView(l, {0, 0, worldW, H});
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
