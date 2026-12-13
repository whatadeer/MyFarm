// Host-native tests for core/gathering: the one yield table behind both
// the player's gatherAt and the clone's deposits.
#include "core/gathering.h"

#include "core/balance.h"
#include "minitest.h"

using core::Decoration;
using core::GatherYield;

static GatherYield roll(Decoration kind, uint8_t tier, uint32_t seed = 5) {
    uint32_t rng = seed;
    return core::rollGatherYield(kind, tier, rng);
}

static void test_base_takes_match_balance() {
    for (uint8_t t = 0; t < 3; t++) {
        CHECK(roll(Decoration::Tree, t).item == core::kItemWood);
        CHECK(roll(Decoration::Tree, t).count == core::kTreeBalance.baseYield[t]);
        CHECK(roll(Decoration::Rock, t).item == core::kItemStone);
        CHECK(roll(Decoration::Rock, t).count == core::kRockBalance.baseYield[t]);
        CHECK(roll(Decoration::Bush, t).item == core::kItemBerries);
        CHECK(roll(Decoration::Bush, t).count == core::kBushBalance.baseYield[t]);
        CHECK(roll(Decoration::Mushroom, t).item == core::kItemMushroom);
        CHECK(roll(Decoration::WildPumpkin, t).item == core::kItemPumpkin);
        CHECK(roll(Decoration::WildSunflower, t).item == core::kItemSunflower);
        CHECK(roll(Decoration::SpiderNest, t).item == core::kItemSilk);
        CHECK(roll(Decoration::SpiderNest, t).count == core::kSpiderNestBalance.baseYield[t]);
    }
    // Graves are props: nothing to gather.
    CHECK(roll(Decoration::Grave, 0).item == core::kItemNone);
}

static void test_ancient_tree_pays_ancient() {
    CHECK(roll(Decoration::Tree, 3).count == core::kTreeAncientYield);
    // ...but a plain tier-2 tree pays the tier-2 rate.
    CHECK(roll(Decoration::Tree, 2).count == core::kTreeBalance.baseYield[2]);
}

static void test_only_rocks_vanish_and_side_roll() {
    CHECK(roll(Decoration::Rock, 0).vanishes);
    CHECK(!roll(Decoration::Tree, 0).vanishes);
    CHECK(!roll(Decoration::Bush, 0).vanishes);
    CHECK(!roll(Decoration::Mushroom, 0).vanishes);
    // Only rocks consume a roll (the ore chance); everything else leaves
    // the stream untouched.
    uint32_t rng = 42;
    core::rollGatherYield(Decoration::Bush, 0, rng);
    CHECK(rng == 42);
    core::rollGatherYield(Decoration::Rock, 0, rng);
    CHECK(rng != 42);
    // The ore side-roll actually fires at its stated rate, roughly.
    int ores = 0;
    uint32_t r = 7;
    for (int i = 0; i < 10000; i++) {
        if (core::rollGatherYield(Decoration::Rock, 0, r).bonus == core::kItemOre) ores++;
    }
    int pct = core::kOreChancePct[0];
    CHECK(ores > 10000 * pct / 100 - 300 && ores < 10000 * pct / 100 + 300);
}

static void test_non_nodes_yield_nothing() {
    CHECK(roll(Decoration::None, 0).item == core::kItemNone);
    CHECK(roll(Decoration::Hedge, 0).count == 0);
    CHECK(roll(Decoration::Pebble, 0).item == core::kItemNone); // pebbles are A-pickups, not gathers
}

int main() {
    printf("test_gathering:\n");
    RUN(test_base_takes_match_balance);
    RUN(test_ancient_tree_pays_ancient);
    RUN(test_only_rocks_vanish_and_side_roll);
    RUN(test_non_nodes_yield_nothing);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
