#pragma once

#include <cstdint>

#include "core/item_db.h"
#include "core/tile.h"

// What a successfully gathered node hands over, BEFORE any skill bonus:
// one table for the player (world_scene's gatherAt) and the Clone Mirror
// (cloneAct), so their ideas of a node's worth cannot drift. The player
// layers yieldBonus and their exclusive bonus rolls (fruit, saplings,
// seed pools) on top; the clone deposits the base take as-is.

namespace core {

struct GatherYield {
    ItemId item;      // the main take
    int count;        // base amount (ancient trees included), no skill bonus
    bool vanishes;    // rocks: gone for good once gathered (no regrow)
    ItemId bonus;     // rolled side item (a rock's ore), kItemNone otherwise
};

// `rngState` advances only for kinds with a side-roll (rocks' ore
// chance) - same draw count as both old call sites.
GatherYield rollGatherYield(Decoration kind, uint8_t decoTier, uint32_t& rngState);

} // namespace core
