#pragma once

#include <vector>

#include <cstdint>

#include "core/rpg_balance.h"

// Phase 3 survival rules: hunger (Fullness), warmth, buffs from food and
// potions, night threats, and the soft knockout. Pure functions of the
// state passed in - the scene supplies the Environment each frame (what
// biome, how dark, near a fire, ...) and applies the returned HP change.

namespace core {
namespace rpg {

// Everything here persists in the save (see rpg-integration.md).
struct SurvivalState {
    float fullness = kFullnessMax;
    float warmth = kWarmthMax;
    // Sub-second accumulators for the slow HP ticks.
    float starveT = 0.0f;
    float freezeT = 0.0f;
    float regenT = 0.0f;
    // Buff timers, seconds of play remaining.
    float warmedSec = 0.0f;      // cold x0.5 (soups, Honey Tea, Warming Brew, Hearth Glow)
    float chillWardSec = 0.0f;   // cold x0 (Chill Ward spell)
    float staminaTonicSec = 0.0f;
    float ironskinSec = 0.0f;
    float swiftSec = 0.0f;
    float nightWardSec = 0.0f;   // no night spawns near you
    float preserveSec = 0.0f;    // Frost "Preserve" window...
    uint16_t preservePct = 100;  // ...buffs gained in it last this % as long
    float wetSec = 0.0f;         // just swam
    // One-shot protections.
    bool returnCharm = false;    // Elixir of Return: next knockout drops nothing
    uint8_t phoenixPct = 0;      // Phoenix Ash armed: next knockout revives in place at this % HP
};

// What the scene knows about where the player is standing this frame.
struct Environment {
    Climate climate = Climate::Meadow;
    float darkness = 0.0f;   // core::darkness(now)
    bool raining = false;    // core::weatherAt(...) == Rain
    bool indoors = false;    // inside an interior room
    bool inMine = false;     // the mine holds a steady temperature
    bool nearCampfire = false; // lit campfire (or a Kindle fire) within kCampfireHeatRadius
    bool nearLamp = false;     // lamp within kLampHeatRadius
    float insulation = 0.0f;   // from armour (gear.h totalInsulation)
    bool sprinting = false;
    bool swimming = false;
};

struct SurvivalTick {
    int hpDelta = 0;            // apply to the player's HP (negative = harm)
    bool hungry = false;        // fullness < kHungryBelow
    bool starving = false;      // fullness == 0
    bool wellFed = false;       // fullness >= kWellFedAtLeast
    bool chilled = false;       // warmth < kChilledBelow
    bool freezing = false;      // warmth == 0
    float staminaRegenMul = 1.0f;
    float speedMul = 1.0f;
};

// Base cold per second for this spot, before armour/buffs. 0 = mild air.
float ambientCold(const Environment& env, bool wet);

// Heat sources per second (campfire, lamp, indoors).
float heatGain(const Environment& env);

// Advance every meter by dt seconds of play.
SurvivalTick tickSurvival(SurvivalState& s, const Environment& env, float dt);

// A bed: costs Fullness, restores Warmth.
void applySleep(SurvivalState& s);

// --- Eating & drinking ---------------------------------------------------------
struct Consumable {
    ItemId item;
    int16_t fullness;   // added to Fullness
    int8_t heal;        // HP restored; -1 = to full
    int16_t warmedSec;  // grants the Warmed buff for this long (0 = none)
    // Potion-only effects (0/false for food).
    bool warmthRefill;
    bool staminaRefill;
    int16_t sapRestore;   // routed to magic.h by the caller
    bool ironskin;
    bool swiftfoot;
    bool nightWard;
    bool staminaTonic;
    bool returnCharm;
    bool maxSapBonus;     // Philosopher's Sap, routed to magic.h
};

// nullptr = not edible/drinkable.
const Consumable* consumableOf(ItemId item);

struct ConsumeResult {
    bool ok = false;
    int heal = 0;          // HP to add (already resolved from -1 using maxHp)
    bool staminaRefill = false;
    int sapRestore = 0;
    bool maxSapBonus = false;
};

// Skill perks that change what a meal does.
struct ConsumeMods {
    bool heartyMeals = false; // Cooking 40: dishes (not raw food) fill 25% more
    bool distilling = false;  // Alchemy 40: potion buffs last 50% longer
};

// Applies the survival-side effects; the caller removes the item, adds the
// heal to HP, and routes sap effects to magic.h. Buff durations are
// stretched by Distilling (potions) and an active Preserve window.
ConsumeResult consume(SurvivalState& s, ItemId item, int maxHp, ConsumeMods mods = {});

// Frost "Preserve": opens a kPreserveWindowSec window in which buffs from
// food and potions last `pct`% as long.
void castPreserve(SurvivalState& s, int pct);

// --- Knockout ------------------------------------------------------------------
// Tools, weapons, armour and Heart Shards are never lost.
bool keptOnKnockout(ItemId item);

struct KnockoutResult {
    bool revivedInPlace = false; // Phoenix Ash caught it
    bool sendHome = false;       // wake at the Camp (spawn if none)
    int hpAfter = 0;
    // Half of each non-gear stack, taken out of `carried`. The scene drops
    // these as ground piles at the knockout tile (or a mine satchel).
    std::vector<ItemStack> dropped;
};

// Resolves HP reaching 0. `carried` is the inventory grid.
KnockoutResult knockOut(SurvivalState& s, int maxHp, ItemBag& carried);

// --- Night threats ------------------------------------------------------------
enum class NightFoe : uint8_t { Wisp = 0, Shade = 1, Frostling = 2, Gravewalker = 3 };
constexpr int kNightFoeKinds = 4;

struct NightFoeDef {
    const char* name;
    int hp;            // before the distance bonus
    int contactDmg;    // raw damage per touch (before armour)
    float speed;       // tiles/s
    int xp;            // Combat XP before the distance bonus
    float chillOnHit;  // Warmth removed per touch
};
const NightFoeDef& nightFoeDef(NightFoe kind);

// Where the spawn check happens.
struct NightSpot {
    Climate climate = Climate::Meadow;
    bool biomeRestored = false; // its school's shrine is lit: half the spawns
    bool indoors = false;       // a lit home is always safe
    int tilesFromSpawn = 0;
    int tilesToLight = 9999;    // nearest lit Campfire/Lamp/Kindle fire
    int tilesToLantern = 9999;  // nearest Spirit Lantern
    int tilesToCamp = 9999;
};
// Spawn chance (percent) for one kNightSpawnCheckSec check; 0 when it may
// not spawn at all (too light, in a safe zone, the quiet heartland,
// warded, at the cap).
int nightSpawnChancePct(const SurvivalState& s, const NightSpot& at, float darkness,
                        int activeFoes);
// Lit ground is a safe zone: night foes won't step onto a tile this close
// to a light (the AI treats it as a wall).
bool inSafeLight(int tilesToLight, int tilesToLantern);
// Which foe the climate sends (temperate biomes mix in Shades).
NightFoe rollNightFoe(Climate c, uint32_t& rng);
int nightFoeHp(NightFoe kind, int tilesFromSpawn);
int nightFoeXp(NightFoe kind, int tilesFromSpawn);
inline bool nightFoesFlee(float darkness) { return darkness < kNightFleeDarkness; }

} // namespace rpg
} // namespace core
