#include "core/mine_decor.h"

#include "core/balance.h"

namespace core {

uint32_t mineDecorHash(int floor, int x, int y, uint32_t salt) {
    uint32_t h = static_cast<uint32_t>(floor) * 0x9E3779B1u;
    h ^= static_cast<uint32_t>(x) * 0x85EBCA6Bu;
    h ^= static_cast<uint32_t>(y) * 0xC2B2AE35u;
    h ^= salt * 0x27D4EB2Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

MineProp mineFloorPropAt(int floor, int x, int y) {
    uint32_t h = mineDecorHash(floor, x, y, 0x50524F50u /* "PROP" */);
    if (h % static_cast<uint32_t>(kMinePropOneIn) != 0) return MineProp::None;
    // Shallow floors: mostly abandoned storage. Deep floors: the old
    // miners' haul, heaped in crates.
    static const MineProp kShallow[16] = {
        MineProp::Crate,      MineProp::Crate,   MineProp::Sack,    MineProp::Sack,
        MineProp::Pot,        MineProp::Pot,     MineProp::SmallCrate, MineProp::SmallCrate,
        MineProp::SmallCrate, MineProp::Jar,     MineProp::Jar,     MineProp::JarPair,
        MineProp::JarPair,    MineProp::BigPot,  MineProp::BigPot,  MineProp::OreBox};
    static const MineProp kDeep[16] = {
        MineProp::OreCrate,   MineProp::OreCrate, MineProp::OreCrate, MineProp::OreBox,
        MineProp::OreBox,     MineProp::OreBox,   MineProp::Crate,    MineProp::Sack,
        MineProp::Pot,        MineProp::SmallCrate, MineProp::SmallCrate, MineProp::Jar,
        MineProp::JarPair,    MineProp::BigPot,   MineProp::BigPot,   MineProp::Jar};
    const MineProp* table = floor >= kMineDeepFloor ? kDeep : kShallow;
    return table[(h / static_cast<uint32_t>(kMinePropOneIn)) % 16];
}

bool minePropIsTall(MineProp p) {
    return p == MineProp::Crate || p == MineProp::Pot || p == MineProp::OreCrate ||
           p == MineProp::JarPair;
}

int mineFloorTier(int floor) {
    if (floor >= kMineDeepestFloor) return 2;
    if (floor >= kMineDeepFloor) return 1;
    return 0;
}

MineWallDecor mineWallDecorAt(int floor, int x, int y, bool brick) {
    uint32_t h = mineDecorHash(floor, x, y, brick ? 0x42524B57u /* "BRKW" */
                                                  : 0x524F434Bu /* "ROCK" */);
    if (brick) {
        uint32_t r = h % static_cast<uint32_t>(kMineBrickDecorOneIn);
        if (r == 0) return MineWallDecor::Gate;
        if (r == 1) return MineWallDecor::Carving;
        return MineWallDecor::None;
    }
    return h % static_cast<uint32_t>(kMineRockGateOneIn) == 0 ? MineWallDecor::Gate
                                                              : MineWallDecor::None;
}

} // namespace core
