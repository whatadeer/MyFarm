// Host-native tests for core/mine_gen: the drunken-miner floor generator.
// The properties that matter to a player: every floor is completable (the
// exit portal and a way further down are both reachable on foot), ore
// respects the depth ladder, spawns are safe, and the whole thing is
// deterministic so a given RNG state always carves the same cave.
#include "core/mine_gen.h"

#include "core/balance.h"

#include <cstring>

#include "minitest.h"

using core::kMineCellArch;
using core::kMineCellBrick;
using core::kMineCellCart;
using core::kMineCellExitUp;
using core::kMineCellFloor;
using core::kMineCellHoleDown;
using core::kMineCellOre;
using core::kMineCellRail;
using core::kMineCellWall;
using core::kMineH;
using core::kMineW;
using core::MineFloorPlan;

// Flood fill from the spawn tile. Walking mode uses exactly the player's
// mineCellBlocked rule; miner mode additionally passes through ore nodes
// (a player with enough Mining level clears them with A), which is the
// honest bar for "can this floor be finished" - see
// test_exit_and_hole_reachable_every_floor.
static void flood(const MineFloorPlan& plan, bool asMiner, bool reach[core::kMineH][core::kMineW]) {
    memset(reach, 0, sizeof(bool) * kMineH * kMineW);
    int stackX[kMineW * kMineH], stackY[kMineW * kMineH], top = 0;
    int sx = static_cast<int>(plan.spawnX), sy = static_cast<int>(plan.spawnY);
    stackX[top] = sx;
    stackY[top] = sy;
    top++;
    reach[sy][sx] = true;
    while (top > 0) {
        top--;
        int x = stackX[top], y = stackY[top];
        static const int kD[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& d : kD) {
            int nx = x + d[0], ny = y + d[1];
            if (nx < 0 || ny < 0 || nx >= kMineW || ny >= kMineH) continue;
            if (reach[ny][nx]) continue;
            uint8_t c = plan.cells[ny][nx];
            if (core::mineCellBlocked(c) && !(asMiner && c >= kMineCellOre)) continue;
            reach[ny][nx] = true;
            stackX[top] = nx;
            stackY[top] = ny;
            top++;
        }
    }
}

static void gen(int floor, uint32_t seed, MineFloorPlan& plan) {
    uint32_t rng = seed;
    core::generateMineFloor(floor, rng, plan);
}

static void test_deterministic() {
    MineFloorPlan a, b;
    gen(3, 12345, a);
    gen(3, 12345, b);
    CHECK(memcmp(a.cells, b.cells, sizeof(a.cells)) == 0);
    CHECK(a.foeCount == b.foeCount);
    for (int i = 0; i < a.foeCount; i++) {
        CHECK(a.foes[i].kind == b.foes[i].kind);
        CHECK(a.foes[i].x == b.foes[i].x && a.foes[i].y == b.foes[i].y);
    }
    // And the RNG state itself advances identically.
    uint32_t r1 = 999, r2 = 999;
    MineFloorPlan c, d;
    core::generateMineFloor(5, r1, c);
    core::generateMineFloor(5, r2, d);
    CHECK(r1 == r2);
}

static void test_exit_and_hole_reachable_every_floor() {
    // "Completable" has two honest tiers. The exit portal must be
    // walk-reachable, full stop (it's beside the spawn). The hole down
    // must be reachable BY A MINER - ore nodes pinching the corridor are
    // gameplay (mine through them), and the generator's repair pass
    // guarantees nothing UNMINABLE (cart, brick ring) ever seals it.
    // Walk-tier reachability is reported for tuning eyes but not gated.
    int walkBlocked = 0, total = 0;
    for (int floor = 1; floor <= 12; floor++) {
        for (uint32_t seed = 1; seed <= 25; seed++) {
            MineFloorPlan plan;
            gen(floor, seed * 7919u, plan);
            bool walk[kMineH][kMineW], mine[kMineH][kMineW];
            flood(plan, false, walk);
            flood(plan, true, mine);
            int exits = 0, holes = 0;
            bool exitOk = false, holeWalk = false, holeMine = false;
            for (int y = 0; y < kMineH; y++) {
                for (int x = 0; x < kMineW; x++) {
                    uint8_t c = plan.cells[y][x];
                    if (c == kMineCellExitUp) {
                        exits++;
                        exitOk = walk[y][x];
                    }
                    if (c == kMineCellHoleDown) {
                        holes++;
                        holeWalk = holeWalk || walk[y][x];
                        holeMine = holeMine || mine[y][x];
                    }
                }
            }
            CHECK(exits == 1);
            CHECK(holes >= 1);
            CHECK(exitOk);
            CHECK(holeMine);
            total++;
            if (!holeWalk) walkBlocked++;
        }
    }
    printf("    (hole needs mining through an ore pinch on %d/%d floors)\n", walkBlocked, total);
}

static void test_spawn_area_open_and_borders_solid() {
    for (uint32_t seed = 1; seed <= 40; seed++) {
        MineFloorPlan plan;
        gen(1 + static_cast<int>(seed % 9), seed * 31u, plan);
        // Player spawn tile is standable and beside the exit portal.
        CHECK(plan.spawnX == 3.5f && plan.spawnY == 3.5f);
        CHECK(!core::mineCellBlocked(plan.cells[3][3]));
        CHECK(plan.cells[2][2] == kMineCellExitUp);
        // The outer ring never gets carved - the map edge reads as rock.
        for (int x = 0; x < kMineW; x++) {
            CHECK(plan.cells[0][x] == kMineCellWall);
            CHECK(plan.cells[kMineH - 1][x] == kMineCellWall);
        }
        for (int y = 0; y < kMineH; y++) {
            CHECK(plan.cells[y][0] == kMineCellWall);
            CHECK(plan.cells[y][kMineW - 1] == kMineCellWall);
        }
    }
}

static void test_ore_respects_depth_ladder() {
    for (int floor = 1; floor <= 10; floor++) {
        for (uint32_t seed = 1; seed <= 15; seed++) {
            MineFloorPlan plan;
            gen(floor, seed * 101u, plan);
            for (int y = 0; y < kMineH; y++) {
                for (int x = 0; x < kMineW; x++) {
                    uint8_t c = plan.cells[y][x];
                    if (c >= kMineCellOre) {
                        int kind = c - kMineCellOre;
                        CHECK(kind >= 0 && kind < 8);
                        CHECK(floor >= core::kMineNodes[kind].minFloor);
                        // No ore inside the spawn pocket.
                        CHECK(!(x < 6 && y < 6));
                    }
                }
            }
        }
    }
}

static void test_foes_spawn_away_and_scale_with_depth() {
    for (int floor = 1; floor <= 10; floor++) {
        for (uint32_t seed = 1; seed <= 15; seed++) {
            MineFloorPlan plan;
            gen(floor, seed * 733u, plan);
            CHECK(plan.foeCount <= 8);
            int hpBonus = floor / 4;
            for (int i = 0; i < plan.foeCount; i++) {
                const core::MineFoeSpawn& s = plan.foes[i];
                // Never inside the 9x9 spawn corner - no ambushes at the
                // ladder.
                CHECK(!(s.x < 9.0f && s.y < 9.0f));
                CHECK(s.kind <= 5);
                if (floor < 2) CHECK(s.kind == 0);
                if (floor < 6) CHECK(s.kind != 2);
                if (floor < core::kSpiderFromFloor) CHECK(s.kind != 3 && s.kind != 5);
                if (floor < core::kGoldSpiderFromFloor) CHECK(s.kind != 5);
                if (floor < core::kGhostFromFloor) CHECK(s.kind != 4);
                if (s.kind == 3) CHECK(s.variant < 4);
                CHECK(s.hp == core::foeBaseHp(s.kind) + hpBonus);
                // Spawned on an open cell, feet-centered.
                CHECK(plan.cells[static_cast<int>(s.y)][static_cast<int>(s.x)] == kMineCellFloor);
            }
        }
    }
}

static void test_halloween_foes_turn_up_deep() {
    // Deep floors field all three new foes across a spread of seeds.
    int spiders = 0, ghosts = 0, golden = 0;
    for (uint32_t seed = 1; seed <= 400; seed++) {
        MineFloorPlan plan;
        gen(8, seed * 131u, plan);
        for (int i = 0; i < plan.foeCount; i++) {
            spiders += plan.foes[i].kind == 3;
            ghosts += plan.foes[i].kind == 4;
            golden += plan.foes[i].kind == 5;
        }
    }
    CHECK(spiders > 100);
    CHECK(ghosts > 50);
    CHECK(golden > 0);
    CHECK(golden * 5 < spiders); // rare
}

static void test_brick_room_integrity() {
    // Whenever a brick room appears, its arch doorway must pierce the
    // south wall in a walkable pair and the room interior must be open.
    int roomsSeen = 0;
    for (uint32_t seed = 1; seed <= 60; seed++) {
        MineFloorPlan plan;
        gen(4, seed * 977u, plan);
        bool hasBrick = false;
        for (int y = 0; y < kMineH && !hasBrick; y++) {
            for (int x = 0; x < kMineW && !hasBrick; x++) {
                hasBrick = plan.cells[y][x] == kMineCellBrick;
            }
        }
        if (!hasBrick) continue;
        roomsSeen++;
        int arches = 0;
        for (int y = 0; y < kMineH; y++) {
            for (int x = 0; x < kMineW; x++) {
                if (plan.cells[y][x] == kMineCellArch) {
                    arches++;
                    CHECK(!core::mineCellBlocked(kMineCellArch));
                    // Each arch cell pairs with another arch directly
                    // above or below (the two-row south wall).
                    bool paired = (y > 0 && plan.cells[y - 1][x] == kMineCellArch) ||
                                  (y < kMineH - 1 && plan.cells[y + 1][x] == kMineCellArch);
                    CHECK(paired);
                }
            }
        }
        CHECK(arches == 2);
    }
    // The 55% roll should have produced plenty of rooms across 60 seeds.
    CHECK(roomsSeen > 15);
}

int main() {
    printf("test_mine_gen:\n");
    RUN(test_deterministic);
    RUN(test_exit_and_hole_reachable_every_floor);
    RUN(test_spawn_area_open_and_borders_solid);
    RUN(test_ore_respects_depth_ladder);
    RUN(test_foes_spawn_away_and_scale_with_depth);
    RUN(test_halloween_foes_turn_up_deep);
    RUN(test_brick_room_integrity);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
