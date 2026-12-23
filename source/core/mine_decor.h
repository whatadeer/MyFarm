#pragma once

#include <cstdint>

// Mine decor: purely cosmetic scatter decided at DRAW time from a hash of
// (floor, x, y) - never stored, never an RNG draw, so the floor layouts
// that core/mine_gen carves (and tests/test_mine_gen pins) stay
// byte-identical. The scene maps the answers to atlas sprites.

namespace core {

// Deterministic mixing hash of a mine cell. `salt` separates independent
// decisions on the same cell (prop vs. wall decor vs. hole variant).
uint32_t mineDecorHash(int floor, int x, int y, uint32_t salt);

// Floor-prop scatter (Dungeon_probs sheet). Walk-over flavor on open
// floor cells only - the scene asks for kMineCellFloor cells.
enum class MineProp : uint8_t {
    None = 0,
    Crate,      // stacked crate pair (tall)
    Sack,       // open crate, purple lining
    Pot,        // tall clay pot (tall)
    OreCrate,   // crate pair heaped with ore (tall)
    OreBox,     // single crate of ore
    SmallCrate, // little crate
    Jar,        // small jar
    JarPair,    // a pair of jars
    BigPot,     // squat pot
    Count
};

// Which prop (if any) sits on floor cell (x, y) of `floor`. Deep floors
// (kMineDeepFloor+) lean toward ore crates.
MineProp mineFloorPropAt(int floor, int x, int y);

// Props taller than a tile: the scene skips them directly north of a
// wall, where their art would dangle over the wall band.
bool minePropIsTall(MineProp p);

// Depth tier of a mine floor: 0 = the orange upper caves, 1 = deep
// (kMineDeepFloor+: the pack's darker ground, darker ladder holes),
// 2 = deepest (kMineDeepestFloor+: no ladders left - bare pits into the
// dark, and a heavier gloom).
int mineFloorTier(int floor);

// Wall-face decor (dungeon_walls_decor_gates sheet), asked for plain
// south-facing wall faces only. Brick walls get barred gates and carved
// keystones; natural rock gets the odd barred gate (an old sealed drift).
enum class MineWallDecor : uint8_t { None = 0, Gate, Carving };
MineWallDecor mineWallDecorAt(int floor, int x, int y, bool brick);

} // namespace core
