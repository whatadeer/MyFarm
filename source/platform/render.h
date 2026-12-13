#pragma once

#include <cstdint>

#if defined(__3DS__)
#include <3ds.h>
#include <citro2d.h>
#include <citro3d.h>
#endif

namespace platform {

// RGBA8 packed exactly like citro2d's C2D_Color32 (r in the low byte), so
// colors written by scene code mean the same thing on every backend.
constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) |
           (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24);
}

// Logical screen sizes the scenes draw in. Every backend presents these
// two surfaces - the 3DS as its two physical screens, the raylib build as
// a world view plus a slide-up/stacked touch panel.
inline constexpr float kTopW = 400.0f;
inline constexpr float kTopH = 240.0f;
inline constexpr float kBottomW = 320.0f;
inline constexpr float kBottomH = 240.0f;

// citro2d/citro3d boot, the sprite atlas, and the stereoscopic dual-eye
// draw helpers - reuses the exact pattern proven in the sibling
// homeassist-ds project's source/ui_common.c (stereo_shift()): draw the
// same scene twice per frame, once per eye render target, with each
// sprite's X position offset by depth * slider (sign flipped per eye).
// Only the top screen is stereoscopic; the bottom (touch) screen renders
// once, flat.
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

    // Solid shapes in the current screen. z is citro2d's depth layer
    // (0 = default); backends without a depth buffer draw in call order.
    void fillRect(float x, float y, float w, float h, uint32_t color, float z = 0.0f) const;
    void fillCircle(float cx, float cy, float radius, uint32_t color, float z = 0.0f) const;

    // How many times a frame the top screen is drawn: 2 on the 3DS (one
    // per eye for the stereoscopic slider), 1 everywhere else.
    int eyeCount() const;

    bool ready() const;

private:
#if defined(__3DS__)
    C3D_RenderTarget* top_ = nullptr;
    C3D_RenderTarget* topRight_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;
    C2D_SpriteSheet atlas_ = nullptr;
    C2D_Font font_ = nullptr;
    C2D_TextBuf textBuf_ = nullptr;
#else
    bool ready_ = false;
#endif
};

// STEREO_MAX_PARALLAX_PX * osGet3DSliderState() * depth, sign flipped per
// eye - same technique as homeassist-ds/source/ui_common.c's
// stereo_shift(), ported here since this project draws through the
// Renderer class rather than free functions.
float stereoShift(float depth, int eye);

} // namespace platform
