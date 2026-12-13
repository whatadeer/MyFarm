// Host-native tests for core/fishing: bite timing and the catch roll.
#include "core/fishing.h"

#include "core/balance.h"
#include "minitest.h"

static bool isGem(core::ItemId i) {
    return i == core::kItemRuby || i == core::kItemDiamond || i == core::kItemEmerald ||
           i == core::kItemAmethyst;
}

static int tierOf(core::ItemId i) {
    switch (i) {
        case core::kItemFishSmall:
        case core::kItemShrimp:
        case core::kItemClownfish:
        case core::kItemSnail: return 0;
        case core::kItemFishMed:
        case core::kItemCrab:
        case core::kItemSeahorse:
        case core::kItemOctopus: return 1;
        case core::kItemFishBig:
        case core::kItemLobster:
        case core::kItemRay:
        case core::kItemTurtle: return 2;
        default: return -1;
    }
}

static void test_deterministic() {
    uint32_t a = 42, b = 42;
    core::CatchRoll ra = core::rollCatch(10, a);
    core::CatchRoll rb = core::rollCatch(10, b);
    CHECK(ra.item == rb.item && ra.xp == rb.xp && ra.treasure == rb.treasure);
    CHECK(a == b);
}

static void test_bite_delay_bounds_and_rain() {
    for (uint32_t seed = 1; seed <= 200; seed++) {
        uint32_t r1 = seed, r2 = seed;
        float dry = core::castBiteDelay(r1, false);
        float wet = core::castBiteDelay(r2, true);
        CHECK(dry >= core::kBiteMinSec && dry <= core::kBiteMaxSec);
        // Same draw, scaled by the rain multiplier exactly.
        CHECK(wet == dry * core::kRainBiteMul);
        CHECK(r1 == r2);
    }
}

static void test_no_treasure_below_the_gate() {
    uint32_t rng = 7;
    for (int i = 0; i < 3000; i++) {
        core::CatchRoll c = core::rollCatch(core::kTreasureMinLevel - 1, rng);
        CHECK(!c.treasure);
        CHECK(tierOf(c.item) >= 0); // always sea life, never a gem
    }
}

static void test_high_level_everything_reachable() {
    // At a high level every species, every gem, and both xp paths must
    // turn up across enough casts.
    bool species[3][4] = {};
    bool gems = false;
    uint32_t rng = 1234;
    for (int i = 0; i < 20000; i++) {
        core::CatchRoll c = core::rollCatch(60, rng);
        if (c.treasure) {
            CHECK(isGem(c.item));
            CHECK(c.xp == core::kXpTreasure);
            gems = true;
        } else {
            int t = tierOf(c.item);
            CHECK(t >= 0);
            CHECK(c.xp == core::kXpFish[t]);
            // Mark which of the four pool members we've seen.
            static const core::ItemId kPools[3][4] = {
                {core::kItemFishSmall, core::kItemShrimp, core::kItemClownfish, core::kItemSnail},
                {core::kItemFishMed, core::kItemCrab, core::kItemSeahorse, core::kItemOctopus},
                {core::kItemFishBig, core::kItemLobster, core::kItemRay, core::kItemTurtle},
            };
            for (int k = 0; k < 4; k++) {
                if (kPools[t][k] == c.item) species[t][k] = true;
            }
        }
    }
    CHECK(gems);
    for (int t = 0; t < 3; t++) {
        for (int k = 0; k < 4; k++) CHECK(species[t][k]);
    }
}

static void test_level_shifts_the_haul() {
    // Big catches should be meaningfully more common at high level.
    int bigLow = 0, bigHigh = 0;
    uint32_t rng = 555;
    for (int i = 0; i < 5000; i++) {
        if (tierOf(core::rollCatch(1, rng).item) == 2) bigLow++;
    }
    for (int i = 0; i < 5000; i++) {
        core::CatchRoll c = core::rollCatch(80, rng);
        if (!c.treasure && tierOf(c.item) == 2) bigHigh++;
    }
    CHECK(bigHigh > bigLow * 2);
}

static void test_fine_rod() {
    // Same RNG draw, same stream; the Fine Rod's wait is the plain rod's
    // scaled by kRod2BiteMul, rain or shine.
    for (uint32_t seed = 1; seed <= 300; seed++) {
        for (int rain = 0; rain < 2; rain++) {
            uint32_t a = seed, b = seed;
            float plain = core::castBiteDelay(a, rain != 0, core::kItemFishingRod);
            float fine = core::castBiteDelay(b, rain != 0, core::kItemFishingRod2);
            CHECK(a == b);
            CHECK(fine < plain);
            CHECK(fine > plain * core::kRod2BiteMul - 0.001f &&
                  fine < plain * core::kRod2BiteMul + 0.001f);
            CHECK(fine <= core::kBiteMaxSec * core::kRod2BiteMul + 0.001f);
        }
        // The default argument is the plain rod.
        uint32_t c = seed, d = seed;
        CHECK(core::castBiteDelay(c, false) == core::castBiteDelay(d, false, core::kItemFishingRod));
    }
    CHECK(core::kRod2BiteMul > 0.0f && core::kRod2BiteMul < 1.0f);
    CHECK(core::rodBiteMul(core::kItemFishingRod) == 1.0f);
    // Unlocks later in the Fishing skill; the plain rod is open from Lv 1.
    CHECK(core::rodUnlockLevel(core::kItemFishingRod) == 1);
    CHECK(core::rodUnlockLevel(core::kItemFishingRod2) == core::kRod2FishingLevel);
    CHECK(core::kRod2FishingLevel > 1);
}

int main() {
    printf("test_fishing:\n");
    RUN(test_deterministic);
    RUN(test_bite_delay_bounds_and_rain);
    RUN(test_no_treasure_below_the_gate);
    RUN(test_high_level_everything_reachable);
    RUN(test_level_shifts_the_haul);
    RUN(test_fine_rod);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
