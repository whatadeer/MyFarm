#pragma once

#include <cstdint>

namespace platform {

// RGBA8 packed exactly like citro2d's C2D_Color32 (r in the low byte), so
// colors written by scene code mean the same thing on every backend.
constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
           (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24);
}

// Logical sizes the scenes draw in. The world view ("top") follows the
// window: its size changes when the window does, so scene code reads it
// through topW()/topH() every frame instead of assuming a fixed screen. It
// never drops below kMinTopW x kMinTopH (the original 3DS top screen) or
// grows past kMaxTopW x kMaxTopH. The panel ("bottom": inventory, skills,
// chests, crafting) stays a fixed 320x240 surface, scaled to fit.
inline constexpr float kMinTopW = 400.0f;
inline constexpr float kMinTopH = 240.0f;
inline constexpr float kMaxTopW = 640.0f;
inline constexpr float kMaxTopH = 480.0f;
inline constexpr float kBottomW = 320.0f;
inline constexpr float kBottomH = 240.0f;

// Current world-view size in logical pixels, fixed for the whole frame
// (updated by Renderer::beginFrame()).
float topW();
float topH();

// Draws the two logical surfaces. The `eye` / `stereoDepth` parameters
// are left over from the 3DS's stereoscopic screen: they are accepted and
// ignored (eyeCount() is always 1).
class Renderer {
public:
    bool init();
    void shutdown();

    void beginFrame() const;
    void endFrame() const;

    // eye: 0 = left, 1 = right.
    void beginTop(int eye, uint32_t clearColor) const;
    void beginBottom(uint32_t clearColor) const;

    // stereoDepth: 0 = at the screen plane, higher = pops toward the
    // viewer. Only meaningful for something drawn inside a beginTop()
    // block - drawSpriteFlat() is for the (mono) bottom screen.
    void drawSprite(int index, float x, float y, float stereoDepth, int eye, float scale = 2.0f) const;
    // Horizontally mirrored - so side-view creatures can face the way
    // they're walking (x is still the sprite's left edge on screen).
    void drawSpriteFlipped(int index, float x, float y, float stereoDepth, int eye,
                           float scale = 2.0f) const;
    void drawSpriteFlat(int index, float x, float y, float scale = 2.0f) const;

    // Draws the sprite blended toward `tintColor` by `blend` (0..1), with
    // tintColor's alpha channel controlling overall opacity - used for the
    // build-placement ghost (green when legal, red when not).
    void drawSpriteTinted(int index, float x, float y, float stereoDepth, int eye, float scale,
                          uint32_t tintColor, float blend) const;

    void drawText(const char* text, float x, float y, float stereoDepth, int eye, float scale, uint32_t color) const;
    void drawTextFlat(const char* text, float x, float y, float scale, uint32_t color) const;
    // Width drawText/drawTextFlat would take for `text` at `scale`.
    float textWidth(const char* text, float scale) const;

    // Solid shapes in the current screen. z is citro2d's depth layer
    // (0 = default); backends without a depth buffer draw in call order.
    void fillRect(float x, float y, float w, float h, uint32_t color, float z = 0.0f) const;
    void fillCircle(float cx, float cy, float radius, uint32_t color, float z = 0.0f) const;

    // How many times a frame the top screen is drawn. Always 1 now; kept
    // so the scenes' per-eye loops still compile.
    int eyeCount() const;

    bool ready() const;

private:
    bool ready_ = false;
};

// Always 0 (no stereoscopy). Kept for the scenes' draw calls.
float stereoShift(float depth, int eye);

} // namespace platform
