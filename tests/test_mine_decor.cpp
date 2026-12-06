// Host-native tests for core/mine_decor: the draw-time cosmetic scatter in
// the mine. It must be a pure function of (floor, x, y) - stable frame to
// frame and visit to visit - and must never touch the gameplay RNG, so
// mine_gen's pinned floor layouts are unaffected.
#include "core/mine_decor.h"

#include "core/balance.h"
#include "core/mine_gen.h"

#include <cstring>

#include "minitest.h"

using core::MineProp;

static void test_hash_deterministic_and_salted() {
    for (int f = 1; f <= 12; f++) {
        for (int y = 0; y < core::kMineH; y++) {
            for (int x = 0; x < core::kMineW; x++) {
                CHECK(core::mineDecorHash(f, x, y, 7) == core::mineDecorHash(f, x, y, 7));
            }
        }
    }
    // Different salts / floors / cells give different answers (no
    // degenerate collapse to a constant).
    CHECK(core::mineDecorHash(3, 4, 5, 1) != core::mineDecorHash(3, 4, 5, 2));
    CHECK(core::mineDecorHash(3, 4, 5, 1) != core::mineDecorHash(4, 4, 5, 1));
    CHECK(core::mineDecorHash(3, 4, 5, 1) != core::mineDecorHash(3, 5, 4, 1));
}

static void test_prop_is_pure_function_of_cell() {
    for (int f = 1; f <= 15; f++) {
        for (int y = 0; y < core::kMineH; y++) {
            for (int x = 0; x < core::kMineW; x++) {
                MineProp a = core::mineFloorPropAt(f, x, y);
                MineProp b = core::mineFloorPropAt(f, x, y);
                CHECK(a == b);
                CHECK(static_cast<int>(a) < static_cast<int>(MineProp::Count));
            }
        }
    }
}

static void test_prop_density() {
    // Over many floors the scatter lands near 1 in kMinePropOneIn cells.
    int props = 0, cells = 0;
    for (int f = 1; f <= 200; f++) {
        for (int y = 0; y < core::kMineH; y++) {
            for (int x = 0; x < core::kMineW; x++) {
                cells++;
                if (core::mineFloorPropAt(f, x, y) != MineProp::None) props++;
            }
        }
    }
    double rate = static_cast<double>(props) / cells;
    double want = 1.0 / core::kMinePropOneIn;
    CHECK(rate > want * 0.8 && rate < want * 1.2);
}

static void test_deep_floors_favor_ore_crates() {
    int shallowOre = 0, deepOre = 0, shallowAll = 0, deepAll = 0;
    for (int f = 1; f <= 300; f++) {
        for (int y = 0; y < core::kMineH; y++) {
            for (int x = 0; x < core::kMineW; x++) {
                MineProp p = core::mineFloorPropAt(f, x, y);
                if (p == MineProp::None) continue;
                bool ore = p == MineProp::OreCrate || p == MineProp::OreBox;
                if (f >= core::kMineDeepFloor) {
                    deepAll++;
                    deepOre += ore;
                } else {
                    shallowAll++;
                    shallowOre += ore;
                }
                // Heaped ore crates are a deep-only sight.
                if (f < core::kMineDeepFloor) CHECK(p != MineProp::OreCrate);
            }
        }
    }
    CHECK(shallowAll > 0 && deepAll > 0);
    CHECK(deepOre * shallowAll > shallowOre * deepAll * 3);
}

static void test_decor_leaves_floor_layout_untouched() {
    // Querying decor between two generations must not perturb anything:
    // same RNG state in -> byte-identical plan out.
    for (int f = 1; f <= 10; f++) {
        uint32_t r1 = 0xC0FFEEu + f, r2 = r1;
        core::MineFloorPlan a, b;
        core::generateMineFloor(f, r1, a);
        for (int y = 0; y < core::kMineH; y++) {
            for (int x = 0; x < core::kMineW; x++) (void)core::mineFloorPropAt(f, x, y);
        }
        core::generateMineFloor(f, r2, b);
        CHECK(r1 == r2);
        CHECK(std::memcmp(a.cells, b.cells, sizeof(a.cells)) == 0);
    }
}

static void test_tall_props() {
    CHECK(core::minePropIsTall(MineProp::Crate));
    CHECK(core::minePropIsTall(MineProp::Pot));
    CHECK(core::minePropIsTall(MineProp::OreCrate));
    CHECK(!core::minePropIsTall(MineProp::Jar));
    CHECK(!core::minePropIsTall(MineProp::None));
}

static void test_wall_decor_rules() {
    int brickGate = 0, carving = 0, rockGate = 0, rockCarving = 0, cells = 0;
    for (int f = 1; f <= 200; f++) {
        for (int y = 0; y < core::kMineH; y++) {
            for (int x = 0; x < core::kMineW; x++) {
                cells++;
                core::MineWallDecor b = core::mineWallDecorAt(f, x, y, true);
                core::MineWallDecor r = core::mineWallDecorAt(f, x, y, false);
                CHECK(b == core::mineWallDecorAt(f, x, y, true));
                brickGate += b == core::MineWallDecor::Gate;
                carving += b == core::MineWallDecor::Carving;
                rockGate += r == core::MineWallDecor::Gate;
                rockCarving += r == core::MineWallDecor::Carving;
            }
        }
    }
    // Carvings are brick-only; rates land near their balance odds.
    CHECK(rockCarving == 0);
    double want = static_cast<double>(cells) / core::kMineBrickDecorOneIn;
    CHECK(brickGate > want * 0.8 && brickGate < want * 1.2);
    CHECK(carving > want * 0.8 && carving < want * 1.2);
    double wantRock = static_cast<double>(cells) / core::kMineRockGateOneIn;
    CHECK(rockGate > wantRock * 0.8 && rockGate < wantRock * 1.2);
}

static void test_floor_tiers() {
    CHECK(core::mineFloorTier(1) == 0);
    CHECK(core::mineFloorTier(core::kMineDeepFloor - 1) == 0);
    CHECK(core::mineFloorTier(core::kMineDeepFloor) == 1);
    CHECK(core::mineFloorTier(core::kMineDeepestFloor - 1) == 1);
    CHECK(core::mineFloorTier(core::kMineDeepestFloor) == 2);
    CHECK(core::mineFloorTier(99) == 2);
    CHECK(core::kMineDeepFloor < core::kMineDeepestFloor);
    // Monotone: going down never lightens the caves.
    for (int f = 1; f < 60; f++) CHECK(core::mineFloorTier(f + 1) >= core::mineFloorTier(f));
}

int main() {
    printf("test_mine_decor\n");
    RUN(test_hash_deterministic_and_salted);
    RUN(test_prop_is_pure_function_of_cell);
    RUN(test_prop_density);
    RUN(test_deep_floors_favor_ore_crates);
    RUN(test_decor_leaves_floor_layout_untouched);
    RUN(test_tall_props);
    RUN(test_wall_decor_rules);
    RUN(test_floor_tiers);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
