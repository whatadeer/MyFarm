#include "core/clone_brain.h"

#include "core/balance.h"
#include "core/crop.h"

namespace core {

static int clampNodeTier(uint8_t tier) {
    return tier >= kNodeTiers ? kNodeTiers - 1 : tier;
}

bool cloneWants(const CloneJobCtx& c, const Tile& t) {
    int tier = clampNodeTier(t.decoTier);
    switch (c.task) {
        case 1: // lumberjack (trees + fallen logs)
            return (t.decoration == Decoration::Tree && nodeReady(t, c.now) &&
                    c.loggingLv >= treeLevelReq(t.decoTier, c.biome)) ||
                   t.decoration == Decoration::FallenLog;
        case 2: // miner (rocks + loose pebbles)
            return (t.decoration == Decoration::Rock && nodeReady(t, c.now) &&
                    c.miningLv >= kRockBalance.levelReq[tier]) ||
                   t.decoration == Decoration::Pebble;
        case 3: // forager (bushes, mushrooms, RIPE wild patches)
            return (t.decoration == Decoration::Bush || t.decoration == Decoration::Mushroom ||
                    ((t.decoration == Decoration::WildPumpkin ||
                      t.decoration == Decoration::WildSunflower) &&
                     c.wildStage == 3)) &&
                   nodeReady(t, c.now) &&
                   c.foragingLv >= (t.decoration == Decoration::Bush
                                        ? kBushBalance.levelReq[tier]
                                    : t.decoration == Decoration::Mushroom
                                        ? kMushroomBalance.levelReq[tier]
                                        : kWildPatchBalance.levelReq[tier]);
        case 4: // farmer: harvest > water > plant
            return (t.hasCrop && (canHarvest(t, c.now) || !t.watered)) ||
                   (c.hasSeed && t.tilled && !t.hasCrop && t.placed == Placed::None);
        default:
            return false;
    }
}

int cloneCatchUpActions(int64_t awaySec) {
    if (awaySec <= 5) return 0;
    if (awaySec > kCloneCatchUpMaxSec) awaySec = kCloneCatchUpMaxSec;
    double perAction = static_cast<double>(kCloneWorkSec) + static_cast<double>(kCloneCatchUpTravelSec);
    int n = static_cast<int>(static_cast<double>(awaySec) / perAction);
    return n > kCloneCatchUpMaxActions ? kCloneCatchUpMaxActions : n;
}

} // namespace core
