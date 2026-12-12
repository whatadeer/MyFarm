// Host-native tests for core/clone_brain: which tiles each clone task
// hunts for.
#include "core/clone_brain.h"
#include "core/job_board.h"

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
    CHECK(core::cloneWantsPile(6, -2, R, false, false));  // out in the field
    CHECK(!core::cloneWantsPile(R + 1, 0, R, false, true)); // beyond its patch
    // Its own drop pile: only worth moving into a chest with room.
    CHECK(!core::cloneWantsPile(1, 2, R, true, false));
    CHECK(core::cloneWantsPile(1, 2, R, true, true));
    // Another clone's drop pile out in its patch: same rule, so two
    // haulers never ferry each other's haul back and forth.
    CHECK(!core::cloneWantsPile(7, 7, R, true, false));
    CHECK(core::cloneWantsPile(7, 7, R, true, true));
}

static void test_job_board_claims() {
    core::JobBoard b;
    CHECK(b.claim(5, -3, 0));
    CHECK(b.claim(5, -3, 0));       // re-claiming your own is fine
    CHECK(!b.claim(5, -3, 1));      // someone else's
    CHECK(b.takenByOther(5, -3, 1));
    CHECK(!b.takenByOther(5, -3, 0));
    CHECK(!b.takenByOther(-3, 5, 1)); // keys don't mix up x and y
    b.release(5, -3, 1);             // not yours: no effect
    CHECK(b.takenByOther(5, -3, 1));
    b.release(5, -3, 0);
    CHECK(!b.takenByOther(5, -3, 1));
    CHECK(b.claim(5, -3, 1));
    CHECK(b.claimCount() == 1);
}

static void test_job_board_shared_scans() {
    core::JobBoard b;
    CHECK(b.cached(0, 0, 1, 10.0) == nullptr);
    b.store(0, 0, 1, 10.0, {{3, 4, 2}, {5, 6, 0}});
    const auto* hit = b.cached(0, 0, 1, 10.5);
    CHECK(hit && hit->size() == 2 && (*hit)[0].biome == 2);
    CHECK(b.cached(0, 0, 2, 10.5) == nullptr);  // per trade
    CHECK(b.cached(-1, 0, 1, 10.5) == nullptr); // per chunk
    CHECK(b.cached(0, 0, 1, 10.0 + core::kJobBoardTtl) == nullptr); // stale
    CHECK(b.cached(0, 0, 1, 9.0) == nullptr); // clock went backwards
    b.invalidate();
    CHECK(b.cached(0, 0, 1, 10.5) == nullptr);
}

static void test_job_board_budget() {
    core::JobBoard b;
    b.beginFrame(2);
    CHECK(b.takeScan());
    CHECK(b.takeScan());
    CHECK(!b.takeScan()); // spent until the next frame
    b.beginFrame(1);
    CHECK(b.takeScan());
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
    RUN(test_job_board_claims);
    RUN(test_job_board_shared_scans);
    RUN(test_job_board_budget);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
