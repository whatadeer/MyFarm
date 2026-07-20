// Host-native tests for core/cart: the one track follower behind both
// the overworld rails and the mine's runs.
#include "core/cart.h"

#include <cmath>
#include <cstring>

#include "minitest.h"

using core::CartRide;
using core::CartStep;

// A tiny 8x8 track board; '#' = rail.
struct Board {
    char cells[8][9];
};
static bool railAt(const void* pv, int32_t x, int32_t y) {
    const Board* b = static_cast<const Board*>(pv);
    if (x < 0 || y < 0 || x >= 8 || y >= 8) return false;
    return b->cells[y][x] == '#';
}

static CartStep tick(CartRide& r, float* x, float* y, const Board& b, float dt = 0.05f) {
    return core::cartFollow(r, x, y, dt, railAt, &b);
}

static void test_straight_run_snaps_centers() {
    Board b = {{
        "........",
        "..####..",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    }};
    CartRide r;
    r.dirX = 1;
    r.decidedX = 2;
    r.decidedY = 1;
    float x = 2.5f, y = 1.5f;
    // Small steps: rolling until the nose crosses the next center.
    CartStep s = tick(r, &x, &y, b, 0.01f);
    CHECK(s == CartStep::Rolling);
    // Ride until the first crossing; it must snap exactly to a center
    // and keep heading east.
    int guard = 0;
    while (tick(r, &x, &y, b, 0.02f) != CartStep::Crossed && guard++ < 100) {}
    CHECK(guard < 100);
    CHECK(x == 3.5f && y == 1.5f);
    CHECK(r.dirX == 1 && r.dirY == 0);
}

static void test_corner_turns_never_reverses() {
    Board b = {{
        "........",
        "..###...",
        "....#...",
        "....#...",
        "........",
        "........",
        "........",
        "........",
    }};
    CartRide r;
    r.dirX = 1;
    r.decidedX = 2;
    r.decidedY = 1;
    float x = 2.5f, y = 1.5f;
    // Ride east into the corner at (4,1): the track bends south.
    int guard = 0;
    while (!(r.dirY == 1) && guard++ < 300) {
        CHECK(tick(r, &x, &y, b) != CartStep::Ended);
    }
    CHECK(guard < 300);
    CHECK(r.dirX == 0 && r.dirY == 1); // turned south, not back west
    CHECK(x == 4.5f && y == 1.5f);     // decided exactly at the corner center
}

static void test_end_of_line() {
    Board b = {{
        "........",
        "..##....",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    }};
    CartRide r;
    r.dirX = 1;
    r.decidedX = 2;
    r.decidedY = 1;
    float x = 2.5f, y = 1.5f;
    int guard = 0;
    CartStep s = CartStep::Rolling;
    while (s != CartStep::Ended && guard++ < 300) s = tick(r, &x, &y, b);
    CHECK(guard < 300);
    // Stopped ON the last rail's center, not off the end of the track.
    CHECK(x == 3.5f && y == 1.5f);
}

static void test_lone_rail_ends_immediately() {
    // A single rail tile: the first crossing finds nowhere to go (and
    // must NOT reverse back the way it came).
    Board b = {{
        "........",
        "..##....",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    }};
    CartRide r;
    r.dirX = 1;
    r.decidedX = 2;
    r.decidedY = 1;
    float x = 2.5f, y = 1.5f;
    int guard = 0;
    CartStep s = CartStep::Rolling;
    while (s != CartStep::Ended && guard++ < 300) {
        s = tick(r, &x, &y, b);
        CHECK(r.dirX >= 0); // never flipped back west
    }
    CHECK(s == CartStep::Ended);
}

int main() {
    printf("test_cart:\n");
    RUN(test_straight_run_snaps_centers);
    RUN(test_corner_turns_never_reverses);
    RUN(test_end_of_line);
    RUN(test_lone_rail_ends_immediately);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
