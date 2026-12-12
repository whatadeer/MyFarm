#pragma once

#include <cstdint>

#include "core/tile.h"

// The Clone Mirror's job-spotting rules: which tiles each task cares
// about. Kept pure (skill gates and ripeness in, yes/no out) so the
// scan can't drift from what cloneAct is willing to do when it arrives.
// The scene owns the scan geometry, walking, cooldowns, and the acting.

namespace core {

// Tasks: 0 resting, 1 lumberjack, 2 miner, 3 forager, 4 farmer,
// 5 rancher, 6 fisher, 7 hauler.
constexpr int kCloneTaskCount = 8;

struct CloneJobCtx {
    uint8_t task = 0;
    int loggingLv = 1;
    int miningLv = 1;
    int foragingLv = 1;
    int biome = 0;      // biomeAt(sx, sy), for per-variation tree gates
    int wildStage = 3;  // wildStageAt() for pumpkin/sunflower patches
    int64_t now = 0;
    // Farmer: is there a seed it may plant (a chest near its spot holds
    // one whose crop your Farming level allows)? Bare soil is only a job
    // when there is - otherwise it would stand at an empty bed forever.
    bool hasSeed = false;
    // Rancher: this Coop/Barn has a grown animal whose produce is due, or
    // this Beehive's honey is ready (the scene reads the animal/hive data).
    bool produceReady = false;
    // Fisher: this water tile touches land, so there's somewhere to stand.
    bool shore = false;
};

bool cloneWants(const CloneJobCtx& c, const Tile& t);

// Hauler: is the ground pile (dx, dy) from its work spot worth carrying?
// Piles out in the field always are. Piles at ANY clone's work spot
// (within kCloneHomePileRing of it, where clones drop their haul when no
// chest has room) only when a chest near this hauler's spot has room -
// otherwise it would put the pile straight back down, or two haulers
// would carry each other's haul back and forth forever.
bool cloneWantsPile(int dxHome, int dyHome, int radius, bool atCloneSpot, bool chestHasRoom);

// How many actions `awaySec` seconds of absence is worth (0 when the gap
// is short enough that live updates already covered it).
int cloneCatchUpActions(int64_t awaySec);

} // namespace core
