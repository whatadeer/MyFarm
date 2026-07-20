// Host-native tests for core/mine_combat: foe brains, swing math,
// drops, and the food table.
#include "core/mine_combat.h"

#include <cmath>

#include "minitest.h"

using core::MineFoe;

static bool openFloor(const void*, float, float) { return false; } // never blocked
static bool wallEverywhere(const void*, float, float) { return true; }

static MineFoe makeFoe(uint8_t kind, float x, float y) {
    MineFoe e = {};
    e.kind = kind;
    e.x = x;
    e.y = y;
    e.hp = 3;
    return e;
}

static void test_apply_hit_range_and_knockback() {
    MineFoe e = makeFoe(0, 5.0f, 5.0f);
    // Out of the swing arc: untouched.
    CHECK(!core::applyHit(e, 7.0f, 5.0f, 2));
    CHECK(e.hp == 3 && e.hurtT == 0.0f);
    // In range: damage, hit-flash, knockback pointing away, length 7.
    CHECK(core::applyHit(e, 5.0f, 5.6f, 2));
    CHECK(e.hp == 1);
    CHECK(e.hurtT > 0.0f);
    CHECK(e.vy < 0.0f); // shoved north, away from a swing from the south
    float mag = std::sqrt(e.vx * e.vx + e.vy * e.vy);
    CHECK(std::fabs(mag - 7.0f) < 0.01f);
}

static void test_drops() {
    uint32_t rng = 5;
    bool potion = false, coal = false, stone = false;
    for (int i = 0; i < 2000; i++) {
        core::ItemId d = core::rollFoeDrop(0, rng); // slimes always pay out
        CHECK(d == core::kItemPotion || d == core::kItemCoal || d == core::kItemStone);
        potion = potion || d == core::kItemPotion;
        coal = coal || d == core::kItemCoal;
        stone = stone || d == core::kItemStone;
    }
    CHECK(potion && coal && stone);
    bool shroom = false, nothing = false;
    for (int i = 0; i < 2000; i++) {
        core::ItemId d = core::rollFoeDrop(1, rng);
        CHECK(d == core::kItemMushroom || d == core::kItemNone);
        shroom = shroom || d == core::kItemMushroom;
        nothing = nothing || d == core::kItemNone;
    }
    CHECK(shroom && nothing);
    for (int i = 0; i < 500; i++) {
        core::ItemId d = core::rollFoeDrop(2, rng);
        CHECK(d == core::kItemCoal || d == core::kItemNone);
    }
}

static void test_heal_table() {
    CHECK(core::healValueOf(core::kItemBerries) == 1);
    CHECK(core::healValueOf(core::kItemHoney) == 3);
    CHECK(core::healValueOf(core::kItemPotion) == 4);
    CHECK(core::healValueOf(core::kItemTurtle) == 4);
    CHECK(core::healValueOf(core::kItemFishSmall) == 2);
    CHECK(core::healValueOf(core::kItemAxe) == 0);   // tools aren't food
    CHECK(core::healValueOf(core::kItemStone) == 0); // neither are rocks
}

static void test_slime_hop_cycle() {
    uint32_t rng = 11;
    MineFoe e = makeFoe(0, 8.5f, 8.5f);
    e.aiT = 0.0f;
    // First tick: winds up a hop toward the player (within 6 tiles).
    core::mineFoeTick(e, 0.016f, 10.5f, 8.5f, openFloor, nullptr, rng);
    CHECK(e.hopping);
    CHECK(e.vx > 0.0f); // toward the player, east
    CHECK(std::fabs(e.vy) < 0.01f);
    // Ride the hop out: it ends, velocity zeroes, a rest timer starts.
    for (int i = 0; i < 60; i++) core::mineFoeTick(e, 0.016f, 10.5f, 8.5f, openFloor, nullptr, rng);
    CHECK(!e.hopping);
    CHECK(e.vx == 0.0f && e.vy == 0.0f);
    CHECK(e.x > 8.5f); // the hop actually moved it
}

static void test_walls_stop_walkers_not_bats() {
    uint32_t rng = 3;
    MineFoe slime = makeFoe(0, 8.5f, 8.5f);
    slime.hopping = true;
    slime.aiT = 10.0f; // stay mid-hop
    slime.vx = 2.0f;
    core::mineFoeTick(slime, 0.1f, 20.0f, 8.5f, wallEverywhere, nullptr, rng);
    CHECK(slime.x == 8.5f); // couldn't move...
    CHECK(slime.vx == 0.0f); // ...and the push died against the wall

    MineFoe bat = makeFoe(1, 8.5f, 8.5f);
    core::mineFoeTick(bat, 0.1f, 20.0f, 8.5f, wallEverywhere, nullptr, rng);
    CHECK(bat.x > 8.5f); // bats fly over walls
    // But never out of the arena.
    MineFoe edge = makeFoe(1, core::kMineW - 1.3f, 8.5f);
    edge.vx = 10.0f;
    for (int i = 0; i < 50; i++) {
        core::mineFoeTick(edge, 0.1f, core::kMineW + 5.0f, 8.5f, wallEverywhere, nullptr, rng);
    }
    CHECK(edge.x < core::kMineW - 1.2f + 0.001f);
}

static void test_touch_detection() {
    uint32_t rng = 17;
    MineFoe e = makeFoe(0, 5.0f, 5.0f);
    CHECK(core::mineFoeTick(e, 0.001f, 5.3f, 5.0f, openFloor, nullptr, rng));  // touching
    MineFoe far = makeFoe(0, 5.0f, 5.0f);
    CHECK(!core::mineFoeTick(far, 0.001f, 7.0f, 5.0f, openFloor, nullptr, rng));
}

int main() {
    printf("test_mine_combat:\n");
    RUN(test_apply_hit_range_and_knockback);
    RUN(test_drops);
    RUN(test_heal_table);
    RUN(test_slime_hop_cycle);
    RUN(test_walls_stop_walkers_not_bats);
    RUN(test_touch_detection);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
