// Host-native tests for core/clone_brain: which tiles each clone task
// hunts for.
#include "core/clone_brain.h"

#include "core/balance.h"
#include "core/crop.h"

#include "minitest.h"

using core::CloneJobCtx;
using core::Decoration;
using core::Placed;
using core::Tile;

static void test_resting_wants_nothing() {
    CloneJobCtx c;
    c.task = 0;
    Tile t;
    t.decoration = Decoration::Tree;
    CHECK(!core::cloneWants(c, t));
}

static void test_lumberjack() {
    CloneJobCtx c;
    c.task = 1;
    c.loggingLv = 100;
    Tile tree;
    tree.decoration = Decoration::Tree;
    CHECK(core::cloneWants(c, tree));
    // Below the variation's gate: leave it alone.
    c.loggingLv = 1;
    tree.decoTier = 2;
    c.biome = 2; // a fancier biome, higher gate
    if (core::treeLevelReq(2, 2) > 1) CHECK(!core::cloneWants(c, tree));
    // A regrowing stump is no job either.
    Tile stump;
    stump.decoration = Decoration::Tree;
    stump.depleted = true;
    stump.timestamp = 1000;
    c.now = 1001;
    c.loggingLv = 100;
    CHECK(!core::cloneWants(c, stump));
    // Deadfall logs are always fair game.
    Tile log;
    log.decoration = Decoration::FallenLog;
    CHECK(core::cloneWants(c, log));
}

static void test_miner() {
    CloneJobCtx c;
    c.task = 2;
    c.miningLv = 100;
    Tile rock;
    rock.decoration = Decoration::Rock;
    CHECK(core::cloneWants(c, rock));
    c.miningLv = 1;
    rock.decoTier = 2; // gold gates at 50
    CHECK(!core::cloneWants(c, rock));
    Tile pebble;
    pebble.decoration = Decoration::Pebble;
    CHECK(core::cloneWants(c, pebble)); // pebbles need no level
}

static void test_forager() {
    CloneJobCtx c;
    c.task = 3;
    c.foragingLv = 100;
    Tile bush;
    bush.decoration = Decoration::Bush;
    CHECK(core::cloneWants(c, bush));
    Tile patch;
    patch.decoration = Decoration::WildPumpkin;
    c.wildStage = 2; // still growing: not yet
    CHECK(!core::cloneWants(c, patch));
    c.wildStage = 3;
    CHECK(core::cloneWants(c, patch));
    Tile shroom;
    shroom.decoration = Decoration::Mushroom;
    shroom.decoTier = 2; // skull mushrooms gate at 40
    c.foragingLv = 1;
    CHECK(!core::cloneWants(c, shroom));
}

static void test_farmer() {
    CloneJobCtx c;
    c.task = 4;
    // Ripe crop: harvest.
    Tile ripe;
    ripe.tilled = true;
    core::plantCrop(ripe, 0, 0);
    c.now = 1000000;
    CHECK(core::cloneWants(c, ripe));
    // Growing but unwatered: worth a watering trip.
    Tile dry;
    dry.tilled = true;
    core::plantCrop(dry, 0, 0);
    c.now = 1;
    CHECK(core::cloneWants(c, dry));
    // Growing and already watered: nothing to do here.
    Tile wet;
    wet.tilled = true;
    core::plantCrop(wet, 0, 0);
    wet.watered = true;
    CHECK(!core::cloneWants(c, wet));
    // Bare tilled soil: plant something - but only with a seed to plant,
    // or it would stand at the empty bed forever.
    Tile soil;
    soil.tilled = true;
    CHECK(!core::cloneWants(c, soil));
    c.hasSeed = true;
    CHECK(core::cloneWants(c, soil));
}

static void test_catch_up_budget() {
    CHECK(core::cloneCatchUpActions(0) == 0);
    CHECK(core::cloneCatchUpActions(5) == 0); // live updates covered it
    CHECK(core::cloneCatchUpActions(50) == 10); // 5 s per action
    // A long absence is capped, not unbounded work on load.
    CHECK(core::cloneCatchUpActions(7 * 24 * 3600) == core::kCloneCatchUpMaxActions);
    CHECK(core::cloneCatchUpActions(-100) == 0); // clock went backwards
}

static void test_rancher() {
    core::CloneJobCtx c;
    c.task = 5;
    core::Tile coop;
    coop.placed = core::Placed::Coop;
    CHECK(!core::cloneWants(c, coop)); // nothing due yet
    c.produceReady = true;
    CHECK(core::cloneWants(c, coop));
    core::Tile hive;
    hive.placed = core::Placed::Beehive;
    CHECK(core::cloneWants(c, hive));
    core::Tile grass; // readiness alone isn't a job without a building
    CHECK(!core::cloneWants(c, grass));
}

static void test_fisher() {
    core::CloneJobCtx c;
    c.task = 6;
    core::Tile water;
    water.terrain = core::Terrain::Water;
    CHECK(!core::cloneWants(c, water)); // mid-lake: nowhere to stand
    c.shore = true;
    CHECK(core::cloneWants(c, water));
    water.placed = core::Placed::Bridge;
    CHECK(!core::cloneWants(c, water));
    core::Tile grass;
    CHECK(!core::cloneWants(c, grass));
}

static void test_hauler() {
    core::CloneJobCtx c;
    c.task = 7;
    core::Tile grass;
    CHECK(!core::cloneWants(c, grass)); // works piles, not tiles
    const int R = core::kCloneWorkRadius;
    CHECK(core::cloneWantsPile(6, -2, R, false));  // out in the field
    CHECK(!core::cloneWantsPile(R + 1, 0, R, true)); // beyond its patch
    // Its own drop pile: only worth moving into a chest with room.
    CHECK(!core::cloneWantsPile(1, 2, R, false));
    CHECK(core::cloneWantsPile(1, 2, R, true));
}

int main() {
    printf("test_clone_brain:\n");
    RUN(test_resting_wants_nothing);
    RUN(test_lumberjack);
    RUN(test_miner);
    RUN(test_forager);
    RUN(test_farmer);
    RUN(test_rancher);
    RUN(test_fisher);
    RUN(test_hauler);
    RUN(test_catch_up_budget);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
