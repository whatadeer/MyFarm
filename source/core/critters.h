#pragma once

#include <cstdint>

#include "core/chunk.h"
#include "core/item_db.h"

// Wild-animal ambience: the spawn register and the wander brain, pure
// and host-tested. The scene owns spawn PLACEMENT (world scans), the
// despawn radius, and everything audiovisual.

namespace core {

// The registry. Kinds 0/1/4/7/8 are tameable (chicken, cow, pig,
// alpaca, cat); the rest are scenery with opinions.
//  0 chicken  1 cow  2 frog  3 ambient fish  4 pig   5 fox
//  6 wolf     7 alpaca  8 cat  9 wild slime  10 shroomling  11 deer
struct WildAnimal {
    uint8_t kind;
    uint8_t variant; // color art index (0 = classic, 1+ = recolors)
    float x, y;      // feet center, world coords
    float tx, ty;    // wander target
    float moveTimer;
    bool faceLeft = false; // mirror the art when heading left
    int reqT = 0; // frames left on the "I want..." speech bubble
    ItemId reqFood = kItemNone; // which of its two tastes the bubble
                                // shows, rolled fresh per ask
};

// The neighborhood register: given where we are (biome, near a pond,
// far from spawn), who turns up? Fills kind + variant, consuming the
// same RNG draws in the same order the scene always did.
void pickWildSpawn(WildAnimal& w, bool nearWater, Biome biome, bool farOut,
                   uint32_t& rngState);

// Step-legality callback: may `w` set its wander target onto tile
// (nx, ny)? The scene answers with blocksMovement + the cliff rule
// (fish instead require open unfrozen water). Plain function pointer +
// context, wall_autotile-style - no <functional> in core/.
using StepFn = bool (*)(const void* ctx, const WildAnimal& w, int32_t nx, int32_t ny);

// One wander tick: think (retarget on the move timer) + glide toward
// the target + facing. Everything but the legality answer is decided
// here.
void wildAnimalTick(WildAnimal& w, float dt, StepFn stepOk, const void* ctx,
                    uint32_t& rngState);

} // namespace core
