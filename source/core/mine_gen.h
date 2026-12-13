#pragma once

#include <cstdint>

#include "core/item_db.h"

// Mine floor generation: pure "drunken miner" carving - floor number and
// RNG state in, cell grid + spawn point + foe spawns out. No <3ds.h>, no
// atlas indices, host-testable like the rest of core/. The scene copies
// the plan into its live grid and keeps combat/draw state to itself.

namespace core {

inline constexpr int kMineW = 26;
inline constexpr int kMineH = 16;

// Cell kinds in the mine grid. Ore nodes are kMineCellOre + node index
// (0..7, indexing kMineNodes).
inline constexpr uint8_t kMineCellFloor = 0;
inline constexpr uint8_t kMineCellWall = 1;     // natural boulder wall
inline constexpr uint8_t kMineCellHoleDown = 2; // descend to the next floor
inline constexpr uint8_t kMineCellExitUp = 3;   // portal back up one floor
inline constexpr uint8_t kMineCellRail = 4;
inline constexpr uint8_t kMineCellCart = 5;
inline constexpr uint8_t kMineCellBrick = 6; // built brick-room wall
inline constexpr uint8_t kMineCellArch = 7;  // brick room's walkable doorway
inline constexpr uint8_t kMineCellOre = 10;

// Walkability of a cell for the player and for reachability checks: walls
// (boulder and brick), parked carts, and un-mined ore nodes block; the
// brick room's arch doorway passes.
inline bool mineCellBlocked(uint8_t cell) {
    return cell == kMineCellWall || cell == kMineCellCart || cell == kMineCellBrick ||
           cell >= kMineCellOre;
}

// Ore node types, in depth order. Index = cell kind minus kMineCellOre.
// levelReq layers a Mining-skill gate over the floor-depth gate, so the
// deep ores are double-locked: get down there AND be good enough.
struct MineNodeInfo {
    int minFloor;
    int weight;
    ItemId drop;
    int dropCount;
    ItemId bonus; // kItemNone = no bonus drop
    int xp;
    int levelReq; // Mining level to crack it
};
inline constexpr MineNodeInfo kMineNodes[8] = {
    /* stone    */ {1, 30, kItemStone, 2, kItemNone, 10, 1},
    /* coal     */ {1, 25, kItemCoal, 2, kItemStone, 12, 8},
    /* copper   */ {3, 18, kItemOre, 1, kItemStone, 16, 18},
    /* gold     */ {5, 10, kItemOre, 2, kItemNone, 20, 35},
    /* ruby     */ {5, 8, kItemRuby, 1, kItemNone, 25, 45},
    /* diamond  */ {7, 6, kItemDiamond, 1, kItemNone, 30, 60},
    /* emerald  */ {7, 6, kItemEmerald, 1, kItemNone, 30, 60},
    /* amethyst */ {9, 4, kItemAmethyst, 1, kItemNone, 35, 75},
};

// Enemy spawn spec. Kinds: 0 = slime, 1 = bat, 2 = small fast bat.
// Transient combat state (velocity, hit-flash...) is the scene's business.
struct MineFoeSpawn {
    uint8_t kind;    // 0 slime 1 bat 2 small bat 3 spider 4 ghost 5 golden spider
    uint8_t variant; // spider color (0 plain, 1 green, 2 purple, 3 red)
    float x, y;
    int hp;
    float aiT; // initial think timer (slime hop / bat wobble phase)
};

struct MineFloorPlan {
    uint8_t cells[kMineH][kMineW];
    float spawnX, spawnY; // player start, beside the exit portal
    MineFoeSpawn foes[8];
    int foeCount;
};

// A foe kind's hit points before the depth bonus (floor / 4).
inline int foeBaseHp(uint8_t kind) {
    static const int kHp[6] = {3, 2, 1, 2, 3, 4};
    return kind < 6 ? kHp[kind] : 1;
}

// Carves `floor` into `plan`. `rngState` is the caller's xorshift32 state
// (the scene's gameplay RNG), advanced in place - the generator is fully
// deterministic given (floor, rngState in).
void generateMineFloor(int floor, uint32_t& rngState, MineFloorPlan& plan);

} // namespace core
