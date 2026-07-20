#include "core/cart.h"

#include <cmath>

namespace core {

CartStep cartFollow(CartRide& ride, float* x, float* y, float dt, RailFn railAt,
                    const void* ctx) {
    *x += static_cast<float>(ride.dirX) * kCartTilesPerSecond * dt;
    *y += static_cast<float>(ride.dirY) * kCartTilesPerSecond * dt;
    int32_t cx = static_cast<int32_t>(std::floor(*x));
    int32_t cy = static_cast<int32_t>(std::floor(*y));
    if (cx == ride.decidedX && cy == ride.decidedY) return CartStep::Rolling;

    // Only commit to the new tile once the cart's nose crosses its
    // center - placed rails snap movement to centers so turns are crisp.
    float lx = *x - static_cast<float>(cx);
    float ly = *y - static_cast<float>(cy);
    bool crossed = (ride.dirX > 0 && lx >= 0.5f) || (ride.dirX < 0 && lx <= 0.5f) ||
                   (ride.dirY > 0 && ly >= 0.5f) || (ride.dirY < 0 && ly <= 0.5f);
    if (!crossed) return CartStep::Rolling;

    ride.decidedX = cx;
    ride.decidedY = cy;
    *x = static_cast<float>(cx) + 0.5f;
    *y = static_cast<float>(cy) + 0.5f;
    if (!railAt(ctx, cx + ride.dirX, cy + ride.dirY)) {
        // Corner or dead end: turn if exactly the track turns, never
        // reverse.
        static const int kDirs[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        int ndx = 0, ndy = 0;
        for (const auto& d : kDirs) {
            if (d[0] == -ride.dirX && d[1] == -ride.dirY) continue;
            if (railAt(ctx, cx + d[0], cy + d[1])) {
                ndx = d[0];
                ndy = d[1];
                break;
            }
        }
        if (ndx == 0 && ndy == 0) return CartStep::Ended;
        ride.dirX = ndx;
        ride.dirY = ndy;
    }
    return CartStep::Crossed;
}

} // namespace core
