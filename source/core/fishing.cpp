#include "core/fishing.h"

#include "core/balance.h"

namespace core {

static uint32_t xorshift32(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

float rodBiteMul(ItemId rod) { return rod == kItemFishingRod2 ? kRod2BiteMul : 1.0f; }

int rodUnlockLevel(ItemId rod) { return rod == kItemFishingRod2 ? kRod2FishingLevel : 1; }

float castBiteDelay(uint32_t& rngState, bool raining, ItemId rod) {
    float t = kBiteMinSec +
              static_cast<float>(xorshift32(rngState) % 100) / 100.0f * (kBiteMaxSec - kBiteMinSec);
    // Fish love rain.
    if (raining) t *= kRainBiteMul;
    t *= rodBiteMul(rod);
    return t;
}

CatchRoll rollCatch(int fishingLevel, uint32_t& rngState) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

    // Rare sunken treasure: a gem straight off the seabed.
    if (fishingLevel >= kTreasureMinLevel &&
        static_cast<int>(rnd() % 100) < kTreasureChancePct) {
        static const ItemId kGems[4] = {kItemRuby, kItemDiamond, kItemEmerald, kItemAmethyst};
        return {kGems[rnd() % 4], kXpTreasure, true};
    }

    // Each tier is a whole pool of sea life (the full Fish Sprites sheet).
    static const ItemId kSmallCatch[4] = {kItemFishSmall, kItemShrimp, kItemClownfish, kItemSnail};
    static const ItemId kMedCatch[4] = {kItemFishMed, kItemCrab, kItemSeahorse, kItemOctopus};
    static const ItemId kBigCatch[4] = {kItemFishBig, kItemLobster, kItemRay, kItemTurtle};

    int wSmall, wMed, wBig;
    fishWeights(fishingLevel, &wSmall, &wMed, &wBig);
    int roll = static_cast<int>(rnd() % static_cast<uint32_t>(wSmall + wMed + wBig));
    int tier;
    ItemId fish;
    if (roll < wSmall) {
        tier = 0;
        fish = kSmallCatch[rnd() % 4];
    } else if (roll < wSmall + wMed) {
        tier = 1;
        fish = kMedCatch[rnd() % 4];
    } else {
        tier = 2;
        fish = kBigCatch[rnd() % 4];
    }
    return {fish, kXpFish[tier], false};
}

} // namespace core
