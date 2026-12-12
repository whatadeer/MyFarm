#pragma once

// Where the world view, the panel and the touch controls land in the
// window - shared by input.cpp (hit-testing) and render.cpp (presenting),
// so what you see is exactly what you can tap.
//
//  Portrait (phones):  world view across the top, the inventory/skills
//                      panel under it, and the virtual stick + buttons in
//                      the space below.
//  Landscape:          world view on the left, the panel docked on the
//                      right (Tab / the BAG button hides it for a full-width
//                      world). Touch controls, if any, overlay the edges.
//
// The world view's logical size follows the space it gets (see fitView in
// layout.cpp): a bigger or wider window shows more of the world instead of
// just scaling the same 400x240 picture up.

#include <raylib.h>

namespace platform::rl {

enum VButton { kVA, kVB, kVX, kVY, kVL, kVR, kVStart, kVSelect, kVBag, kVButtonCount };

struct Layout {
    Rectangle top{};    // where the world view lands in the window
    float viewW = 400.0f, viewH = 240.0f; // the world view's logical size
    Rectangle bottom{}; // the 320x240 panel (valid only when showBottom)
    bool showBottom = true;
    bool portrait = false;

    // Virtual controls (valid only when touchUi).
    bool touchUi = false;
    Vector2 stickCenter{};
    float stickRadius = 0.0f;
    Rectangle buttons[kVButtonCount]{};
};

// Global UI toggles owned by input.cpp.
extern bool gPanelOpen;  // landscape only: is the docked panel shown
extern bool gTouchUi;    // draw + hit-test the virtual controls
extern bool gHeld[kVButtonCount]; // which virtual buttons are down (for highlighting)
extern Vector2 gStickKnob;        // knob offset from stickCenter, in px

Layout computeLayout(int width, int height);

// F11 (input.cpp) - same as platform::toggleFullscreen().
void toggleFullscreen();

// Maps a window point into the panel's 320x240 space. Returns false if the
// point is outside the panel (or the panel is hidden).
bool windowToBottom(const Layout& l, Vector2 p, float* outX, float* outY);

} // namespace platform::rl
