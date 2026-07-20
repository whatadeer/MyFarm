#pragma once

#include <cstdint>

// The minecart track follower: advance along the ride direction, and at
// each tile-center crossing snap crisp, continue straight if the track
// does, take the corner if it must (never reversing), or end the line.
// ONE implementation for the overworld's placed rails and the mine's
// generated runs - they had drifted into two hand-mirrored copies. The
// scene owns mounting, the dismount press, facing, and the messages.

namespace core {

inline constexpr float kCartTilesPerSecond = 7.0f;

// Is (x, y) a track cell? Overworld answers with Terrain::Rail; the mine
// with its rail/cart cells. Plain function pointer + context, like every
// core callback.
using RailFn = bool (*)(const void* ctx, int32_t x, int32_t y);

struct CartRide {
    int dirX = 0, dirY = 0;
    int32_t decidedX = 0, decidedY = 0; // tile whose turn was already chosen
};

enum class CartStep : uint8_t {
    Rolling, // between tile centers - nothing decided this tick
    Crossed, // snapped to a center and kept going (facing may have turned)
    Ended,   // end of the line - the ride is over, dismount
};

// One tick of riding: mutates the ride state and the position in place.
CartStep cartFollow(CartRide& ride, float* x, float* y, float dt, RailFn railAt,
                    const void* ctx);

} // namespace core
