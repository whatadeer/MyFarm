#include "core/gathering.h"

#include "core/balance.h"

namespace core {

static uint32_t xorshift32(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

static int clampNodeTier(uint8_t tier) {
    return tier >= kNodeTiers ? kNodeTiers - 1 : tier;
}

GatherYield rollGatherYield(Decoration kind, uint8_t decoTier, uint32_t& rngState) {
    int tier = clampNodeTier(decoTier);
    switch (kind) {
        case Decoration::Tree:
            // Trees keep their RAW tier for the count: 3 is the ancient
            // giant, which clampNodeTier would fold into tier 2.
            return {kItemWood,
                    decoTier >= 3 ? kTreeAncientYield : kTreeBalance.baseYield[tier], false,
                    kItemNone};
        case Decoration::Rock: {
            bool ore = static_cast<int>(xorshift32(rngState) % 100) < kOreChancePct[tier];
            return {kItemStone, kRockBalance.baseYield[tier], true, ore ? kItemOre : kItemNone};
        }
        case Decoration::Bush:
            return {kItemBerries, kBushBalance.baseYield[tier], false, kItemNone};
        case Decoration::Mushroom:
            return {kItemMushroom, kMushroomBalance.baseYield[tier], false, kItemNone};
        case Decoration::WildPumpkin:
            return {kItemPumpkin, kWildPatchBalance.baseYield[tier], false, kItemNone};
        case Decoration::SpiderNest:
            return {kItemSilk, kSpiderNestBalance.baseYield[tier], false, kItemNone};
        case Decoration::WildSunflower:
            return {kItemSunflower, kWildPatchBalance.baseYield[tier], false, kItemNone};
        default:
            return {kItemNone, 0, false, kItemNone};
    }
}

} // namespace core
