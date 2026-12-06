#pragma once

#include <cstdint>

#include "core/item_db.h"
#include "core/mine_gen.h"

// Mine combat: foe brains, swing resolution, drops, and the food table -
// the numbers half of Milestone 3's fights, host-tested. The scene keeps
// input, player movement, hearts/sfx/status, and the vector bookkeeping.

namespace core {

// A live foe. Kinds as spawned by mine_gen: 0 slime, 1 bat, 2 small
// fast bat, 3 spider, 4 ghost, 5 golden spider.
struct MineFoe {
    uint8_t kind;
    uint8_t variant; // spider color
    float x, y;
    int hp;
    float hurtT;  // hit-flash timer
    float aiT;    // slime: time to next hop; bat: wobble phase
    float vx, vy; // current velocity (incl. knockback)
    bool hopping;
};

inline MineFoe foeFromSpawn(const MineFoeSpawn& s) {
    MineFoe e = {};
    e.kind = s.kind;
    e.variant = s.variant;
    e.x = s.x;
    e.y = s.y;
    e.hp = s.hp;
    e.aiT = s.aiT;
    return e;
}

// Walkability callback into the live mine grid (bats ignore it).
using BlockedFn = bool (*)(const void* ctx, float x, float y);

// One AI tick: slimes hop toward a near player in bursts, bats swoop
// constantly. Integrates position (bats clamp to bounds, walkers slide
// along walls) and returns true when the foe is touching the player -
// the scene answers with invulnerability, hearts, and knockback.
bool mineFoeTick(MineFoe& e, float dt, float playerX, float playerY, BlockedFn blocked,
                 const void* ctx, uint32_t& rngState);

// A swing at (cx, cy) connecting with `e`? Applies damage, hit-flash,
// and knockback; returns true if it connected at all. Death handling
// (drops, XP, erase) is the caller's.
bool applyHit(MineFoe& e, float cx, float cy, int dmg);

// What a dying foe leaves behind (may be kItemNone-free: always drops
// something for slimes, sometimes nothing for bats).
ItemId rollFoeDrop(uint8_t kind, uint32_t& rngState);

// Mining XP for a kill.
int foeKillXp(uint8_t kind);

// Hearts restored by eating this item in the mine; 0 = not food.
int healValueOf(ItemId item);

} // namespace core
