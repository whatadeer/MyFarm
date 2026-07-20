#pragma once

#include <cstdint>

#include "core/tile.h"

// The Clone Mirror's job-spotting rules: which tiles each task cares
// about. Kept pure (skill gates and ripeness in, yes/no out) so the
// scan can't drift from what cloneAct is willing to do when it arrives.
// The scene owns the scan geometry, walking, cooldowns, and the acting.

namespace core {

// Tasks: 0 resting, 1 lumberjack, 2 miner, 3 forager, 4 farmer.
struct CloneJobCtx {
    uint8_t task = 0;
    int loggingLv = 1;
    int miningLv = 1;
    int foragingLv = 1;
    int biome = 0;      // biomeAt(sx, sy), for per-variation tree gates
    int wildStage = 3;  // wildStageAt() for pumpkin/sunflower patches
    int64_t now = 0;
};

bool cloneWants(const CloneJobCtx& c, const Tile& t);

} // namespace core
