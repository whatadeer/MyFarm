#pragma once

#include <cstdint>

#include "core/rpg_balance.h"

// Phase 4 combat numbers: weapon and armour stat tables, the damage
// formulas, and the boss roster. The scene keeps movement, hitboxes and
// animation; this decides how hard things hit.

namespace core {
namespace rpg {

struct WeaponDef {
    ItemId item;
    const char* name;
    int damage;
    float cooldownSec; // replaces kAttackCooldownSec for this weapon
    float reach;       // tiles from the player's centre to the swing point
    int combatReq;     // Combat level needed to wield it
    School school;     // gem blades carry their gem's school; None otherwise
};

// Every weapon, including the existing Axe/Pickaxe (2 damage, the current
// rule in WorldScene::attackSwing) and bare hands (item kItemNone, 1).
const WeaponDef& weaponDef(ItemId item);
bool isWeapon(ItemId item); // a real weapon row (bare hands/other items -> false)
bool canWield(ItemId item, int combatLevel);

enum class ArmourSlot : uint8_t { Helm = 0, Body = 1, Boots = 2 };
constexpr int kArmourSlots = 3;

struct ArmourDef {
    ItemId item;
    const char* name;
    ArmourSlot slot;
    int defense;
    float insulation; // fraction of ambient cold blocked (summed, capped)
    int combatReq;
};
const ArmourDef* armourDef(ItemId item); // nullptr if not armour

// What's worn. kItemNone = empty slot.
struct Loadout {
    ItemId slot[kArmourSlots] = {kItemNone, kItemNone, kItemNone};
};

// Equip into the item's own slot; returns the item it replaced (or
// kItemNone). Refuses (returns `item` back) if it isn't armour or the
// Combat level is too low.
ItemId equip(Loadout& l, ItemId item, int combatLevel);

int totalDefense(const Loadout& l, bool ironskin);
float totalInsulation(const Loadout& l); // capped at kInsulationCap

// Damage the player takes from a raw hit: raw * 10 / (10 + defense),
// rounded to nearest, never below 1.
int damageTaken(int raw, int defense);

// --- Bosses ---------------------------------------------------------------------
enum class Boss : uint8_t {
    Thornmother = 0, // Bloom shrine, meadow
    Rimefang = 1,    // Frost shrine, Snowlands
    Cinderhorn = 2,  // Ember shrine, pine country
    HollowKing = 3,  // Hollow shrine, fall graves
    HeartwoodWarden = 4, // the Ancient Tree's heart
};
constexpr int kBossCount = 5;

struct BossDef {
    const char* name;
    School school;     // its own element (None for the Warden)
    School weakness;   // hits of this school deal kWeaknessMul x
    Climate home;
    int hp;
    int contactDmg;
    int defense;       // flat, subtracted from each hit (min 1)
    int combatSuggested;
    int xp;            // Combat XP
    ItemId shard;      // first-kill drop (kItemNone for the Warden)
    ItemId glyphSeed;  // every-kill drop (kItemNone for the Warden)
};
const BossDef& bossDef(Boss b);

// One hit on a boss. `hitSchool` is the weapon's school (gem blades) or
// the spell's school; School::None for plain steel. Bosses resist their
// own school (half, min 1) and take double from their weakness.
int damageToBoss(Boss b, int raw, School hitSchool);

// The Heartwood Warden: four phases of kWardenPhaseHp, Bloom -> Frost ->
// Ember -> Hollow. Only hits of the current phase's school land.
constexpr int kWardenPhaseHp = 60;
int wardenPhase(int hpRemaining);             // 0..3
School wardenPhaseSchool(int phase);
int damageToWarden(int hpRemaining, int raw, School hitSchool);

} // namespace rpg
} // namespace core
