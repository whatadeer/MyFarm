#pragma once

#include <cstdint>

#include "core/item_db.h"

// Fishing decisions: bite timing and the catch roll. The scene keeps the
// three-state minigame wiring (cast / wait / bite window) and all
// presentation; what you actually hook - species pools per tier, the
// level-shifted weights, sunken treasure - is decided here, host-tested.

namespace core {

struct CatchRoll {
    ItemId item;
    int xp;
    bool treasure; // a gem straight off the seabed (Fishing 4+, rare)
};

// Seconds until the bite after a cast. Consumes one RNG draw; rain makes
// fish bite faster (kRainBiteMul).
float castBiteDelay(uint32_t& rngState, bool raining);

// What the reel brings up at this Fishing level. Advances the gameplay
// RNG stream exactly as the old scene code did: a treasure roll only
// once the level allows it, then the tier weights, then the species.
CatchRoll rollCatch(int fishingLevel, uint32_t& rngState);

} // namespace core
