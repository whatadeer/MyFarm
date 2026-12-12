// raylib backend for platform::Renderer (web + desktop).
//
// The scenes draw two logical surfaces - beginTop() (the world view, sized
// to the window each frame) and beginBottom() (the 320x240 panel). Each
// lands in its own render texture (drawn at kSuper x resolution so text and
// scaled sprites stay crisp), and endFrame() composes them into the window
// per layout.h, with the touch controls on top. No stereoscopy: eyeCount()
// is 1.
#include "platform/render.h"

#include <cmath>
#include <string>

#include <raylib.h>

#include "atlas.h"
#include "platform/input.h"
#include "platform/log.h"
#include "platform_raylib/layout.h"
#include "platform_raylib/paths.h"

namespace platform {

namespace {

struct SrcRect {
    int x, y, w, h;
};
const SrcRect kRects[] = {
#include "atlas_rects.inc"
};
constexpr int kRectCount = static_cast<int>(sizeof(kRects) / sizeof(kRects[0]));

constexpr int kSuper = 2; // render-texture supersampling factor

// The 3DS system font is ~30px per line at scale 1.0; scene code sizes its
// text in those units.
constexpr float kFontPx = 28.0f;

Texture2D gAtlas{};
RenderTexture2D gTop{};
RenderTexture2D gBottom{};
Font gFont{};
bool gOwnFont = false;
enum class Target { None, Top, Bottom } gTarget = Target::None;

// This frame's layout, fixed at beginFrame() so the world view's size
// can't change between the scenes drawing it and endFrame() presenting it.
rl::Layout gLayout{};
int gTopTexW = 0, gTopTexH = 0;

// (Re)creates the world-view render texture when its logical size changes.
void ensureTopTexture(int w, int h) {
    if (w == gTopTexW && h == gTopTexH && gTop.id != 0) return;
    if (gTop.id != 0) UnloadRenderTexture(gTop);
    gTop = LoadRenderTexture(w * kSuper, h * kSuper);
    SetTextureFilter(gTop.texture, TEXTURE_FILTER_BILINEAR);
    gTopTexW = w;
    gTopTexH = h;
}

Color toColor(uint32_t c) {
    return Color{static_cast<unsigned char>(c & 0xFF), static_cast<unsigned char>((c >> 8) & 0xFF),
                 static_cast<unsigned char>((c >> 16) & 0xFF), static_cast<unsigned char>(c >> 24)};
}

void beginTarget(Target t, uint32_t clear) {
    if (gTarget != Target::None) {
        EndMode2D();
        EndTextureMode();
    }
    gTarget = t;
    BeginTextureMode(t == Target::Top ? gTop : gBottom);
    ClearBackground(toColor(clear));
    Camera2D cam{};
    cam.zoom = static_cast<float>(kSuper);
    BeginMode2D(cam);
}

void endTarget() {
    if (gTarget == Target::None) return;
    EndMode2D();
    EndTextureMode();
    gTarget = Target::None;
}

void blit(const RenderTexture2D& rt, Rectangle dst) {
    Rectangle src = {0, 0, static_cast<float>(rt.texture.width), -static_cast<float>(rt.texture.height)};
    DrawTexturePro(rt.texture, src, dst, {0, 0}, 0.0f, WHITE);
}

// The scenes draw the 3DS button glyphs (ui_btn_*) for every prompt; on a
// keyboard those become key caps with the bound key instead.
const char* keyForGlyph(int index) {
    if (platform::lastInputDevice() != platform::InputDevice::Keyboard) return nullptr;
    if (index == atlas_ui_btn_a_idx) return platform::keyName(platform::Button::A);
    if (index == atlas_ui_btn_b_idx) return platform::keyName(platform::Button::B);
    if (index == atlas_ui_btn_x_idx) return platform::keyName(platform::Button::X);
    if (index == atlas_ui_btn_y_idx) return platform::keyName(platform::Button::Y);
    if (index == atlas_ui_btn_l_idx) return platform::keyName(platform::Button::L);
    if (index == atlas_ui_btn_r_idx) return platform::keyName(platform::Button::R);
    return nullptr;
}

void drawKeyCap(const char* key, Rectangle r, Color tint) {
    // Inset to roughly the glyph art's own margins.
    float in = r.width * 0.08f;
    Rectangle cap = {r.x + in, r.y + in, r.width - in * 2.0f, r.height - in * 2.0f};
    unsigned char a = tint.a;
    DrawRectangleRounded(cap, 0.3f, 6, Color{0x3a, 0x30, 0x24, a});
    Rectangle face = {cap.x + cap.width * 0.08f, cap.y + cap.height * 0.07f, cap.width * 0.84f, cap.height * 0.72f};
    DrawRectangleRounded(face, 0.3f, 6, Color{0xF4, 0xEC, 0xD6, a});
    float size = face.height * 0.86f;
    Vector2 m = MeasureTextEx(gFont, key, size, 0.0f);
    if (m.x > face.width * 0.9f) { // "Space", "Shift", "Tab"...
        size *= face.width * 0.9f / m.x;
        m = MeasureTextEx(gFont, key, size, 0.0f);
    }
    DrawTextEx(gFont, key, {face.x + (face.width - m.x) * 0.5f, face.y + (face.height - m.y) * 0.5f}, size, 0.0f,
               Color{0x3a, 0x30, 0x24, a});
}

void drawImage(int index, float x, float y, float sx, float sy, Color tint) {
    if (index < 0 || index >= kRectCount) return;
    if (const char* key = keyForGlyph(index)) {
        drawKeyCap(key, {x, y, kRects[index].w * std::fabs(sx), kRects[index].h * sy}, tint);
        return;
    }
    const SrcRect& r = kRects[index];
    Rectangle src = {static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w),
                     static_cast<float>(r.h)};
    if (sx < 0) src.width = -src.width;
    Rectangle dst = {x, y, r.w * std::fabs(sx), r.h * sy};
    DrawTexturePro(gAtlas, src, dst, {0, 0}, 0.0f, tint);
}

void drawLabel(const char* text, Rectangle r, bool held, bool round) {
    Color bg = held ? Color{255, 255, 255, 120} : Color{255, 255, 255, 50};
    Color edge = Color{255, 255, 255, 110};
    if (round) {
        Vector2 c = {r.x + r.width * 0.5f, r.y + r.height * 0.5f};
        DrawCircleV(c, r.width * 0.5f, bg);
        DrawCircleLinesV(c, r.width * 0.5f, edge);
    } else {
        DrawRectangleRounded(r, 0.5f, 8, bg);
        DrawRectangleRoundedLinesEx(r, 0.5f, 8, 2.0f, edge);
    }
    float size = std::fmin(r.height * 0.55f, 28.0f);
    Vector2 m = MeasureTextEx(gFont, text, size, 1.0f);
    if (m.x > r.width * 0.85f) { // long labels (START/SELECT) shrink to fit
        size *= r.width * 0.85f / m.x;
        m = MeasureTextEx(gFont, text, size, 1.0f);
    }
    DrawTextEx(gFont, text, {r.x + (r.width - m.x) * 0.5f, r.y + (r.height - m.y) * 0.5f}, size, 1.0f,
               Color{255, 255, 255, 220});
}

void drawTouchControls(const rl::Layout& l) {
    if (!l.touchUi) return;
    DrawCircleV(l.stickCenter, l.stickRadius, Color{255, 255, 255, 40});
    DrawCircleLinesV(l.stickCenter, l.stickRadius, Color{255, 255, 255, 90});
    Vector2 knob = {l.stickCenter.x + rl::gStickKnob.x, l.stickCenter.y + rl::gStickKnob.y};
    DrawCircleV(knob, l.stickRadius * 0.42f, Color{255, 255, 255, 110});

    static const char* kLabels[rl::kVButtonCount] = {"A", "B", "X", "Y", "L", "R", "START", "SELECT", "BAG"};
    for (int i = 0; i < rl::kVButtonCount; i++) {
        const Rectangle& r = l.buttons[i];
        if (r.width <= 0) continue;
        drawLabel(kLabels[i], r, rl::gHeld[i], i <= rl::kVY);
    }
}

} // namespace

float stereoShift(float, int) { return 0.0f; }

float topW() { return gLayout.viewW; }
float topH() { return gLayout.viewH; }

bool Renderer::init() {
    gAtlas = LoadTexture(rl::assetPath("atlas.png").c_str());
    if (gAtlas.id == 0) {
        LOG("atlas.png failed to load");
        return false;
    }
    SetTextureFilter(gAtlas, TEXTURE_FILTER_POINT);

    gLayout = rl::computeLayout(GetScreenWidth(), GetScreenHeight());
    ensureTopTexture(static_cast<int>(gLayout.viewW), static_cast<int>(gLayout.viewH));
    gBottom = LoadRenderTexture(static_cast<int>(kBottomW) * kSuper, static_cast<int>(kBottomH) * kSuper);
    SetTextureFilter(gBottom.texture, TEXTURE_FILTER_BILINEAR);

    // The pixel font the asset step bundled (Sprout Lands' own if it found
    // the pack, Jersey 10 otherwise); raylib's built-in one as a last
    // resort.
    std::string fontPath = rl::assetPath("font.ttf");
    if (FileExists(fontPath.c_str())) {
        gFont = LoadFontEx(fontPath.c_str(), 64, nullptr, 0);
        gOwnFont = gFont.texture.id != 0;
    }
    if (!gOwnFont) gFont = GetFontDefault();
    // Text is drawn well below the 64px it's rasterized at; mipmaps keep
    // thin pixel-font strokes from dropping out when it's shrunk.
    if (gOwnFont) {
        GenTextureMipmaps(&gFont.texture);
        SetTextureFilter(gFont.texture, TEXTURE_FILTER_TRILINEAR);
    } else {
        SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
    }

    ready_ = true;
    return true;
}

void Renderer::shutdown() {
    if (gOwnFont) UnloadFont(gFont);
    UnloadRenderTexture(gTop);
    gTop = RenderTexture2D{};
    gTopTexW = gTopTexH = 0;
    UnloadRenderTexture(gBottom);
    UnloadTexture(gAtlas);
    ready_ = false;
}

void Renderer::beginFrame() const {
    gLayout = rl::computeLayout(GetScreenWidth(), GetScreenHeight());
    ensureTopTexture(static_cast<int>(gLayout.viewW), static_cast<int>(gLayout.viewH));
}

void Renderer::endFrame() const {
    endTarget();
    const rl::Layout& l = gLayout;
    BeginDrawing();
    ClearBackground(Color{14, 18, 10, 255});
    blit(gTop, l.top);
    if (l.showBottom) blit(gBottom, l.bottom);
    drawTouchControls(l);
    EndDrawing();
}

void Renderer::beginTop(int, uint32_t clearColor) const { beginTarget(Target::Top, clearColor); }

void Renderer::beginBottom(uint32_t clearColor) const { beginTarget(Target::Bottom, clearColor); }

void Renderer::drawSprite(int index, float x, float y, float, int, float scale) const {
    drawImage(index, x, y, scale, scale, WHITE);
}

void Renderer::drawSpriteFlipped(int index, float x, float y, float, int, float scale) const {
    drawImage(index, x, y, -scale, scale, WHITE);
}

void Renderer::drawSpriteFlat(int index, float x, float y, float scale) const {
    drawImage(index, x, y, scale, scale, WHITE);
}

void Renderer::drawSpriteTinted(int index, float x, float y, float, int, float scale, uint32_t tintColor,
                                float blend) const {
    // citro2d blends each texel toward the tint; a multiply tint lerped
    // from white by `blend` reads the same for the green/red build ghost.
    Color t = toColor(tintColor);
    auto mix = [blend](unsigned char c) {
        return static_cast<unsigned char>(255.0f + (static_cast<float>(c) - 255.0f) * blend);
    };
    drawImage(index, x, y, scale, scale, Color{mix(t.r), mix(t.g), mix(t.b), t.a});
}

void Renderer::drawText(const char* text, float x, float y, float, int, float scale, uint32_t color) const {
    DrawTextEx(gFont, text, {x, y}, kFontPx * scale, 0.0f, toColor(color));
}

float Renderer::textWidth(const char* text, float scale) const {
    return MeasureTextEx(gFont, text, kFontPx * scale, 0.0f).x;
}

void Renderer::drawTextFlat(const char* text, float x, float y, float scale, uint32_t color) const {
    DrawTextEx(gFont, text, {x, y}, kFontPx * scale, 0.0f, toColor(color));
}

void Renderer::fillRect(float x, float y, float w, float h, uint32_t color, float) const {
    DrawRectangleRec({x, y, w, h}, toColor(color));
}

void Renderer::fillCircle(float cx, float cy, float radius, uint32_t color, float) const {
    DrawCircleV({cx, cy}, radius, toColor(color));
}

int Renderer::eyeCount() const { return 1; }

bool Renderer::ready() const { return ready_; }

} // namespace platform
