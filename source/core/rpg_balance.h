#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/balance.h"
#include "core/chunk.h"
#include "core/daylight.h"
#include "core/item_db.h"
#include "core/skills.h"

// The survival-RPG layer (phases 3-7 of docs/design/rpg.md): every new ID
// and every tunable number in one place, the way balance.h is for the
// farming game. Nothing in here is wired into a scene yet - see
// docs/design/rpg-integration.md for exactly how each block merges into
// the existing tables once the web/iOS port branch has landed.
//
// Everything lives in core::rpg so none of it can collide with names the
// port branch adds to core:: in the meantime.

namespace core {
namespace rpg {

// --- Skills -----------------------------------------------------------------
// TODO(rpg-merge): append these five to core::Skill in skills.h with the SAME
// values (10-14), bump kSkillCount to 15, add their names to kSkillNames,
// and bump the save version so save.cpp writes/reads 15 XP slots (see
// rpg-integration.md). They level on the existing curve (core::levelForXp).
enum class RpgSkill : uint8_t {
    Cooking = 10,
    Smithing = 11,
    Alchemy = 12,
    Combat = 13,
    Spiritcraft = 14,
};
constexpr int kRpgSkillFirst = 10;
constexpr int kRpgSkillCount = 5;
constexpr int kAllSkillCount = kRpgSkillFirst + kRpgSkillCount; // 15
constexpr const char* kRpgSkillNames[kRpgSkillCount] = {
    "Cooking", "Smithing", "Alchemy", "Combat", "Spiritcraft",
};

// Any skill as one index: core::Skill 0-9, RpgSkill 10-14. Recipes and
// milestones gate on either kind (wool clothes are a Herding thing,
// charcoal a Logging thing).
using SkillIdx = uint8_t;
constexpr SkillIdx sk(Skill s) { return static_cast<SkillIdx>(s); }
constexpr SkillIdx sk(RpgSkill s) { return static_cast<SkillIdx>(s); }

// --- Spells (IDs only; the table is magic.cpp) -------------------------------
enum class School : uint8_t { Bloom = 0, Frost = 1, Ember = 2, Hollow = 3, None = 255 };
constexpr int kSchoolCount = 4;

enum SpellId : uint8_t {
    // Bloom (meadow)
    kSpellQuicken = 0,
    kSpellMend,
    kSpellThornwall,
    kSpellVerdantBurst,
    // Frost (Snowlands)
    kSpellFrostbolt,
    kSpellPreserve,
    kSpellChillWard,
    kSpellBlizzard,
    // Ember (campfire / pine country)
    kSpellKindle,
    kSpellStoke,
    kSpellFireball,
    kSpellPhoenixAsh,
    // Hollow (fall / graves)
    kSpellShadeStep,
    kSpellGraveSight,
    kSpellHollowHelper, // a shade double that works one task for a while...
    kSpellMirrorBind,   // ...and its full form: the spirit bound in the Clone Mirror
    kSpellCount, // 16
};

// --- Items ------------------------------------------------------------------
// TODO(rpg-merge): append every entry below to core::ItemIdValue in
// item_db.h (in this order, after the port's own appends), add the
// matching kItemTable rows from kRpgItemDefs, then delete kRpgItemBase and
// this table. Until then the IDs sit in a range of their own (0x4000+)
// that can never collide with a real ItemId. Copper ore is NOT new: the
// existing kItemOre becomes "Copper Ore" (rename its kItemTable name).
constexpr ItemId kRpgItemBase = 0x4000;

enum RpgItemId : ItemId {
    // Materials
    kRpgCopperBar = kRpgItemBase,
    kRpgGoldOre,
    kRpgGoldBar,
    kRpgWool,
    kRpgSapFlask,
    kRpgHeartShardBloom,
    kRpgHeartShardFrost,
    kRpgHeartShardEmber,
    kRpgHeartShardHollow,
    kRpgTruffle,  // pigs snuffle these up (today they give a plain Mushroom)
    kRpgGlowcap,  // tier-1 mushroom nodes, Mycology 15 - an Alchemy reagent
    kRpgSkullcap, // tier-2 mushroom nodes, Mycology 40 - an Alchemy reagent
    // Weapons (wood -> stone -> copper -> gold -> gem)
    kRpgWoodSword,
    kRpgStoneSword,
    kRpgCopperSword,
    kRpgGoldSword,
    kRpgEmeraldBlade,  // Bloom
    kRpgDiamondBlade,  // Frost
    kRpgRubyBlade,     // Ember
    kRpgAmethystBlade, // Hollow
    // Armour: helm / body / boots per tier
    kRpgWoolHood,
    kRpgWoolCoat,
    kRpgWoolBoots,
    kRpgCopperHelm,
    kRpgCopperMail,
    kRpgCopperBoots,
    kRpgGoldHelm,
    kRpgGoldPlate,
    kRpgGoldBoots,
    kRpgCrystalHelm,
    kRpgCrystalPlate,
    kRpgCrystalBoots,
    // Cooked dishes
    kRpgRoastMinnow,
    kRpgToastedMushroom,
    kRpgFriedEgg,
    kRpgHoneyTea,
    kRpgBerryTart,
    kRpgBread,
    kRpgVeggieSoup,
    kRpgFishStew,
    kRpgPancakes,
    kRpgGardenSalad,
    kRpgPumpkinSoup,
    kRpgCauliflowerGratin,
    kRpgFruitBowl,
    kRpgSeafoodPlatter,
    kRpgStarfruitGlaze,
    kRpgHearthFeast,
    kRpgTruffleOmelette,
    kRpgSeaChowder,
    // Potions (the existing kItemPotion is the basic Healing Potion)
    kRpgStaminaTonic,
    kRpgWarmingBrew,
    kRpgSapTincture,
    kRpgIronskinElixir,
    kRpgSwiftfootDraught,
    kRpgNightWard,
    kRpgGlyphFertilizer,
    kRpgGreaterHealing,
    kRpgElixirOfReturn,
    kRpgPhilosophersSap,
    // Placeable stations
    kRpgForge,
    kRpgCauldron,
    kRpgSapTap,
    kRpgGreenhouse,    // Farming 20
    kRpgSpiritLantern, // blueprint (Farmer spirit): a big night-safe light
    kRpgHotSpring,     // blueprint (Smith spirit): a warm pool, any biome
    // Glyph seeds, one per spell, in SpellId order
    kRpgGlyphSeedFirst,
    kRpgItemEnd = kRpgGlyphSeedFirst + kSpellCount,
};
constexpr int kRpgItemCount = kRpgItemEnd - kRpgItemBase;

inline bool isRpgItem(ItemId id) { return id >= kRpgItemBase && id < kRpgItemEnd; }
constexpr ItemId glyphSeedFor(SpellId s) {
    return static_cast<ItemId>(kRpgGlyphSeedFirst + static_cast<int>(s));
}
inline bool isGlyphSeed(ItemId id) {
    return id >= kRpgGlyphSeedFirst && id < kRpgItemEnd;
}
inline SpellId spellOfSeed(ItemId id) { return static_cast<SpellId>(id - kRpgGlyphSeedFirst); }

// Row layout matches core::ItemDef so the merge is a copy-paste.
// TODO(rpg-merge): ItemCategory has no Weapon/Armour/Food yet - weapons and
// armour ride on Tool (never stacked, never dropped on knockout), dishes and
// potions on Crop (edible). Add real categories when the inventory UI wants
// to sort by them.
constexpr ItemDef kRpgItemDefs[kRpgItemCount] = {
    {"Copper Bar", ItemCategory::Material, 99},
    {"Gold Ore", ItemCategory::Material, 99},
    {"Gold Bar", ItemCategory::Material, 99},
    {"Wool", ItemCategory::Material, 99},
    {"Sap Flask", ItemCategory::Material, 99},
    {"Bloom Heart Shard", ItemCategory::Material, 1},
    {"Frost Heart Shard", ItemCategory::Material, 1},
    {"Ember Heart Shard", ItemCategory::Material, 1},
    {"Hollow Heart Shard", ItemCategory::Material, 1},
    {"Truffle", ItemCategory::Material, 99},
    {"Glowcap", ItemCategory::Material, 99},
    {"Skullcap", ItemCategory::Material, 99},
    {"Wood Sword", ItemCategory::Tool, 1},
    {"Stone Sword", ItemCategory::Tool, 1},
    {"Copper Sword", ItemCategory::Tool, 1},
    {"Gold Sword", ItemCategory::Tool, 1},
    {"Emerald Blade", ItemCategory::Tool, 1},
    {"Diamond Blade", ItemCategory::Tool, 1},
    {"Ruby Blade", ItemCategory::Tool, 1},
    {"Amethyst Blade", ItemCategory::Tool, 1},
    {"Wool Hood", ItemCategory::Tool, 1},
    {"Wool Coat", ItemCategory::Tool, 1},
    {"Wool Boots", ItemCategory::Tool, 1},
    {"Copper Helm", ItemCategory::Tool, 1},
    {"Copper Mail", ItemCategory::Tool, 1},
    {"Copper Boots", ItemCategory::Tool, 1},
    {"Gold Helm", ItemCategory::Tool, 1},
    {"Gold Plate", ItemCategory::Tool, 1},
    {"Gold Boots", ItemCategory::Tool, 1},
    {"Crystal Helm", ItemCategory::Tool, 1},
    {"Crystal Plate", ItemCategory::Tool, 1},
    {"Crystal Boots", ItemCategory::Tool, 1},
    {"Roast Minnow", ItemCategory::Crop, 20},
    {"Toasted Mushroom", ItemCategory::Crop, 20},
    {"Fried Egg", ItemCategory::Crop, 20},
    {"Honey Tea", ItemCategory::Crop, 20},
    {"Berry Tart", ItemCategory::Crop, 20},
    {"Bread", ItemCategory::Crop, 20},
    {"Veggie Soup", ItemCategory::Crop, 20},
    {"Fish Stew", ItemCategory::Crop, 20},
    {"Pancakes", ItemCategory::Crop, 20},
    {"Garden Salad", ItemCategory::Crop, 20},
    {"Pumpkin Soup", ItemCategory::Crop, 20},
    {"Cauliflower Gratin", ItemCategory::Crop, 20},
    {"Fruit Bowl", ItemCategory::Crop, 20},
    {"Seafood Platter", ItemCategory::Crop, 20},
    {"Starfruit Glaze", ItemCategory::Crop, 20},
    {"Hearth Feast", ItemCategory::Crop, 20},
    {"Truffle Omelette", ItemCategory::Crop, 20},
    {"Sea Chowder", ItemCategory::Crop, 20},
    {"Stamina Tonic", ItemCategory::Crop, 20},
    {"Warming Brew", ItemCategory::Crop, 20},
    {"Sap Tincture", ItemCategory::Crop, 20},
    {"Ironskin Elixir", ItemCategory::Crop, 20},
    {"Swiftfoot Draught", ItemCategory::Crop, 20},
    {"Night Ward", ItemCategory::Crop, 20},
    {"Glyph Fertilizer", ItemCategory::Material, 20},
    {"Greater Healing", ItemCategory::Crop, 20},
    {"Elixir of Return", ItemCategory::Crop, 5},
    {"Philosopher's Sap", ItemCategory::Crop, 5},
    {"Forge", ItemCategory::Placeable, 99},
    {"Cauldron", ItemCategory::Placeable, 99},
    {"Sap Tap", ItemCategory::Placeable, 99},
    {"Greenhouse", ItemCategory::Placeable, 99},
    {"Spirit Lantern", ItemCategory::Placeable, 99},
    {"Hot Spring", ItemCategory::Placeable, 99},
    {"Quicken Glyph", ItemCategory::Seed, 99},
    {"Mend Glyph", ItemCategory::Seed, 99},
    {"Thornwall Glyph", ItemCategory::Seed, 99},
    {"Verdant Burst Glyph", ItemCategory::Seed, 99},
    {"Frostbolt Glyph", ItemCategory::Seed, 99},
    {"Preserve Glyph", ItemCategory::Seed, 99},
    {"Chill Ward Glyph", ItemCategory::Seed, 99},
    {"Blizzard Glyph", ItemCategory::Seed, 99},
    {"Kindle Glyph", ItemCategory::Seed, 99},
    {"Stoke Glyph", ItemCategory::Seed, 99},
    {"Fireball Glyph", ItemCategory::Seed, 99},
    {"Phoenix Ash Glyph", ItemCategory::Seed, 99},
    {"Shade Step Glyph", ItemCategory::Seed, 99},
    {"Grave Sight Glyph", ItemCategory::Seed, 99},
    {"Hollow Helper Glyph", ItemCategory::Seed, 99},
    {"Mirror Bind Glyph", ItemCategory::Seed, 99},
};

// Def lookup across both ranges (existing kItemTable and the RPG table).
inline const ItemDef* anyItemDef(ItemId id) {
    if (isRpgItem(id)) return &kRpgItemDefs[id - kRpgItemBase];
    if (id > kItemNone && id < kItemCount) return &kItemTable[id];
    return nullptr;
}

// --- A minimal item bag ------------------------------------------------------
// The RPG modules spend/receive items through this instead of
// core::Inventory, because Inventory looks up maxStack in kItemTable and
// would index out of range on an RPG id before the merge.
// TODO(rpg-merge): once the IDs live in ItemIdValue, replace ItemBag with
// core::Inventory (countOf -> Inventory::count, take -> remove, give -> add).
struct ItemCount {
    ItemId item = kItemNone;
    uint16_t count = 0;
};
using ItemBag = std::vector<ItemCount>;

inline int countOf(const ItemBag& bag, ItemId item) {
    int n = 0;
    for (const ItemCount& s : bag)
        if (s.item == item) n += s.count;
    return n;
}
inline void give(ItemBag& bag, ItemId item, int n) {
    if (n <= 0) return;
    for (ItemCount& s : bag)
        if (s.item == item) {
            s.count = static_cast<uint16_t>(s.count + n);
            return;
        }
    bag.push_back({item, static_cast<uint16_t>(n)});
}
inline bool take(ItemBag& bag, ItemId item, int n) {
    if (countOf(bag, item) < n) return false;
    for (size_t i = 0; i < bag.size() && n > 0;) {
        if (bag[i].item != item) {
            i++;
            continue;
        }
        int t = bag[i].count < n ? bag[i].count : n;
        bag[i].count = static_cast<uint16_t>(bag[i].count - t);
        n -= t;
        if (bag[i].count == 0)
            bag.erase(bag.begin() + static_cast<long>(i));
        else
            i++;
    }
    return true;
}

// Deterministic RNG matching the xorshift32 the rest of core uses.
inline uint32_t rpgRand(uint32_t& s) {
    if (s == 0) s = 0x9E3779B9u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

// --- Climate ----------------------------------------------------------------
// Same values as core::Biome (chunk.h) for the five that exist, plus Fall.
// TODO(rpg-merge): the port branch adds the fall/graves biome; set
// Climate::Fall to its Biome value (and widen the tables below if it adds
// more than one biome).
enum class Climate : uint8_t { Meadow = 0, Birch = 1, Cherry = 2, Pine = 3, Snow = 4, Fall = 5 };
constexpr int kClimateCount = 6;
inline Climate climateOf(Biome b) { return static_cast<Climate>(b); }

// =============================================================================
// Phase 3: survival
// =============================================================================
// Meters tick on PLAY time (dt), never on the wall clock: the world keeps
// growing while the app is closed, but you don't starve in your sleep.

constexpr float kFullnessMax = 100.0f;
constexpr float kWarmthMax = 100.0f;

// Full -> empty in 40 minutes of ordinary play (just under one 48-minute
// day), so two or three meals a day.
constexpr float kFullnessDrainPerSec = 100.0f / 2400.0f;
constexpr float kSprintHungerMul = 1.5f;
constexpr float kSwimHungerMul = 1.25f;
constexpr float kChilledHungerMul = 1.25f; // shivering burns calories

constexpr float kHungryBelow = 25.0f;   // stamina regen halves
constexpr float kRegenFedAtLeast = 50.0f;
constexpr float kWellFedAtLeast = 80.0f;
constexpr float kStarveHpEverySec = 30.0f;  // at 0 fullness
constexpr float kRegenHpEverySec = 60.0f;   // fullness >= 50
constexpr float kWellFedRegenEverySec = 20.0f; // fullness >= 80
constexpr float kHungryStaminaMul = 0.5f;
constexpr float kWellFedStaminaMul = 1.25f;
constexpr float kSleepFullnessCost = 20.0f; // a bed fast-forwards the night

// Warmth: ambient cold per second, interpolated from day to night by
// core::darkness(). Indexed by Climate.
struct ColdRate {
    float day;
    float night;
};
constexpr ColdRate kAmbientCold[kClimateCount] = {
    {0.00f, 0.06f}, // Meadow   - a night outside leaves you chilled, not frozen
    {0.00f, 0.06f}, // Birch
    {0.00f, 0.06f}, // Cherry
    {0.00f, 0.10f}, // Pine
    {0.15f, 0.30f}, // Snow     - 11 min by day, ~5.5 min at night, unprotected
    {0.02f, 0.10f}, // Fall
};
constexpr float kRainCold = 0.05f;     // any rain front
constexpr float kSnowfallCold = 0.10f; // a rain front in the Snowlands
constexpr float kWetCold = 0.10f;      // after swimming
constexpr float kWetLingerSec = 60.0f;

constexpr float kWarmthRecoverPerSec = 0.5f; // when the air isn't cold
constexpr float kCampfireHeatPerSec = 2.0f;  // beats even a Snowlands night
constexpr int kCampfireHeatRadius = 3;       // tiles
constexpr float kLampHeatPerSec = 0.15f;
constexpr int kLampHeatRadius = 2;
constexpr float kIndoorHeatPerSec = 0.5f; // inside any interior: no cold at all
constexpr float kInsulationCap = 0.8f;
constexpr float kWarmedColdMul = 0.5f;    // the "Warmed" buff (soups, tea, brew)
constexpr float kChilledBelow = 30.0f;
constexpr float kChilledStaminaMul = 0.5f;
constexpr float kFreezeHpEverySec = 20.0f; // at 0 warmth
constexpr float kFreezingSpeedMul = 0.8f;

// Hearts: three to start (kMaxHp), one more per 15 Combat levels.
constexpr int kHpPerHeart = 2;
constexpr int kCombatLevelsPerHeart = 15;
inline int maxHpFor(int combatLevel) {
    return kMaxHp + kHpPerHeart * (combatLevel / kCombatLevelsPerHeart);
}

// Soft knockout at 0 HP: wake at the Camp with half HP, and half (rounded
// up) of every carried non-gear stack is left in a satchel where you fell.
constexpr int kKnockoutHpPct = 50;
constexpr float kKnockoutMinFullness = 30.0f;
constexpr float kKnockoutMinWarmth = 50.0f;

// Night threats.
constexpr float kNightThreatDarkness = 0.6f;
constexpr float kNightFleeDarkness = 0.3f; // below this they melt away
constexpr float kNightSpawnCheckSec = 15.0f;
constexpr int kNightMaxFoes = 4;
// A lit Campfire, Lamp, Kindle fire or Spirit Lantern is a safe zone:
// nothing spawns within this radius and night foes won't step inside it.
// A lit home (interior) is always safe.
constexpr int kNightLightSafeRadius = 8;   // campfire / lamp / Kindle
constexpr int kSpiritLanternSafeRadius = 14;
// The heartland is quiet: no night spawns in Meadow/Birch/Cherry within
// this many tiles of spawn. The outer biomes (Pine, Snow, Fall) are
// dangerous from their first tile.
constexpr int kNightQuietCoreTiles = 150;
// A biome whose shrine is restored has half the night spawns.
constexpr int kRestoredNightSpawnPct = 50;
constexpr int kNightCampSafeRadius = 12;  // tiles from the Camp
constexpr int kNightSpawnBasePct = 20;
constexpr int kNightSpawnTilesPerPct = 20; // +1% per 20 tiles from spawn
constexpr int kNightSpawnMaxPct = 60;
constexpr int kNightFoeTilesPerHp = 100;  // +1 HP per 100 tiles out...
constexpr int kNightFoeMaxBonusHp = 6;    // ...up to +6
constexpr int kNightFoeXpPerBonusHp = 2;

// Buff durations granted by consumables (seconds of play).
constexpr float kStaminaTonicSec = 120.0f;
constexpr float kStaminaTonicRegenMul = 2.0f;
constexpr float kWarmingBrewSec = 600.0f;
constexpr float kIronskinSec = 180.0f;
constexpr int kIronskinDefense = 4;
constexpr float kSwiftfootSec = 120.0f;
constexpr float kSwiftfootSpeedMul = 1.25f;
constexpr float kNightWardSec = 300.0f;

// Cooking milestone "Hearty Meals" (Cooking 40): dishes fill 25% more.
constexpr int kHeartyMealsLevel = 40;
constexpr int kHeartyFullnessPct = 125;

// =============================================================================
// Phase 4: gear + bosses (tables in gear.cpp)
// =============================================================================
constexpr int kDamageDefenseScale = 10; // taken = raw * 10 / (10 + defense)
constexpr int kWeaknessMul = 2;         // school weakness doubles a hit
constexpr int kBossRematchSec = kDayLengthSec; // once per real day-cycle

// =============================================================================
// Phase 5: skills
// =============================================================================
// Crafting doubles: +1% per 4 levels, capped at 25% (stackable outputs only).
inline int craftDoubleChancePct(int level) {
    int p = level / 4;
    return p > 25 ? 25 : p;
}

// Combat XP (night foes; boss XP is in gear.cpp). The mine's existing
// kXpKillSlime/kXpKillBat move from Mining to Combat at merge.
constexpr int kXpKillWisp = 10;
constexpr int kXpKillShade = 12;
constexpr int kXpKillFrostling = 14;
constexpr int kXpKillGravewalker = 18;

// Spiritcraft XP.
constexpr int kXpEnchantSoil = 3;
constexpr int kXpPlantGlyph = 5;
constexpr int kXpGlyphHarvest[4] = {20, 35, 60, 120}; // by the spell's slot in its school
constexpr int kXpShrineRestore = 500;
constexpr int kXpTapSap = 5;
// Casting grants Spiritcraft XP equal to the Sap spent.

// Station build costs (wood, stone) - Hammer ghost, like every buildable.
// Gates are skill milestones (kMilestones below) or spirit blueprints, not
// Building levels: the skill that needs the station unlocks it.
// TODO(rpg-merge): add Placed::Forge/Cauldron/SapTap/Greenhouse/
// SpiritLantern/HotSpring/Shrine to tile.h and rows to kBuildables.
constexpr BuildCost kCostForge = {10, 20};
constexpr BuildCost kCostCauldron = {8, 6};
constexpr BuildCost kCostSapTap = {6, 2};
constexpr BuildCost kCostGreenhouse = {30, 20};
constexpr BuildCost kCostSpiritLantern = {6, 6};
constexpr BuildCost kCostHotSpring = {0, 30};
constexpr float kHotSpringHeatPerSec = 3.0f;
constexpr int kHotSpringRadius = 4;
constexpr int kGreenhouseGrowthPct = 125; // and crops grow in any biome inside

// --- Skill milestones ---------------------------------------------------------
// Every skill opens up NEW things to do as it climbs, not just harder
// nodes. Numbers for the mechanical ones sit right below the table.
enum class Unlock : uint8_t {
    SeedSaving,     // Farming
    Greenhouse,
    BumperCrops,
    SapTap,         // Logging
    Charcoal,
    Forge,          // Mining
    Geodes,
    GlyphSense,     // Foraging
    WildHoney,
    Cauldron,       // Mycology
    Glowcaps,
    Skullcaps,
    TruffleHunting, // Herding
    Shearing,
    WarmClothes,
    IceFishing,     // Fishing
    Spearfishing,
    HomeHut,        // Building
    HomeCottage,
    HomeManor,
    CloneMirror,
    DodgeRoll,      // Athletics
    LongStride,
    HoldBreath,     // Swimming
    TreasureDiving,
    CampfireCooking, // Cooking
    HeartyMeals,
    Smelting,       // Smithing
    Reforging,
    Brewing,        // Alchemy
    Distilling,
    ChargedSwing,   // Combat
    Parry,
    CalmSpirits,    // Spiritcraft
    EnchantSoil,
    Count,
};
struct Milestone {
    Unlock unlock;
    SkillIdx skill;
    uint8_t level;
    const char* name;
    const char* what;
};
constexpr Milestone kMilestones[] = {
    {Unlock::SeedSaving, sk(Skill::Farming), 10, "Seed Saving", "harvests return a seed 20% of the time"},
    {Unlock::Greenhouse, sk(Skill::Farming), 20, "Greenhouse", "build one: crops inside grow 1.25x, in any biome (even the Snowlands)"},
    {Unlock::BumperCrops, sk(Skill::Farming), 50, "Bumper Crops", "5% of harvests yield triple"},
    {Unlock::SapTap, sk(Skill::Logging), 5, "Sap Tap", "build one beside a tree: a Sap Flask every 7 minutes"},
    {Unlock::Charcoal, sk(Skill::Logging), 30, "Charcoal", "burn Wood x4 into Coal at the Forge"},
    {Unlock::Forge, sk(Skill::Mining), 10, "Forge", "build one: smelt ore into bars, forge weapons and armour"},
    {Unlock::Geodes, sk(Skill::Mining), 40, "Geodes", "tier-2 rocks drop a random gem 5% of the time"},
    {Unlock::GlyphSense, sk(Skill::Foraging), 15, "Glyph Sense", "glyph seeds turn up 1.5x as often while foraging"},
    {Unlock::WildHoney, sk(Skill::Foraging), 30, "Wild Honey", "foraging a tier-1+ bush sometimes gives Honey"},
    {Unlock::Cauldron, sk(Skill::Mycology), 10, "Cauldron", "build one: brew potions from mushrooms and herbs"},
    {Unlock::Glowcaps, sk(Skill::Mycology), 15, "Glowcaps", "tier-1 mushrooms yield Glowcaps (Alchemy reagent)"},
    {Unlock::Skullcaps, sk(Skill::Mycology), 40, "Skullcaps", "tier-2 mushrooms yield Skullcaps (rare Alchemy reagent)"},
    {Unlock::TruffleHunting, sk(Skill::Herding), 6, "Truffle Hunting", "tame pigs snuffle up Truffles"},
    {Unlock::Shearing, sk(Skill::Herding), 30, "Shearing", "grown alpacas give Wool"},
    {Unlock::WarmClothes, sk(Skill::Herding), 30, "Warm Clothes", "sew Wool into the wool hood, coat and boots"},
    {Unlock::IceFishing, sk(Skill::Fishing), 20, "Ice Fishing", "fish through Snowlands ice"},
    {Unlock::Spearfishing, sk(Skill::Fishing), 40, "Spearfishing", "dive in deep water to take crab, octopus and lobster by hand"},
    {Unlock::HomeHut, sk(Skill::Building), 10, "Hut", "a home for one spirit villager"},
    {Unlock::HomeCottage, sk(Skill::Building), 25, "Cottage", "a home for two spirit villagers"},
    {Unlock::HomeManor, sk(Skill::Building), 45, "Manor", "a home for three spirit villagers"},
    {Unlock::CloneMirror, sk(Skill::Building), 100, "Clone Mirror", "the mirror that holds a bound spirit (needs Mirror Bind)"},
    {Unlock::DodgeRoll, sk(Skill::Athletics), 20, "Dodge Roll", "a quick roll with a moment of invulnerability"},
    {Unlock::LongStride, sk(Skill::Athletics), 45, "Long Stride", "sprinting costs 25% less stamina"},
    {Unlock::HoldBreath, sk(Skill::Swimming), 15, "Hold Breath", "dive under for 6 seconds"},
    {Unlock::TreasureDiving, sk(Skill::Swimming), 35, "Treasure Diving", "sunken chests glint in deep water - dive for them"},
    {Unlock::CampfireCooking, sk(RpgSkill::Cooking), 1, "Campfire Cooking", "cook dishes at any Campfire"},
    {Unlock::HeartyMeals, sk(RpgSkill::Cooking), 40, "Hearty Meals", "dishes fill 25% more"},
    {Unlock::Smelting, sk(RpgSkill::Smithing), 1, "Smelting", "turn ore into bars at the Forge"},
    {Unlock::Reforging, sk(RpgSkill::Smithing), 45, "Reforging", "melt down a gear piece at the Forge for half its bars back"},
    {Unlock::Brewing, sk(RpgSkill::Alchemy), 1, "Brewing", "brew potions at the Cauldron"},
    {Unlock::Distilling, sk(RpgSkill::Alchemy), 40, "Distilling", "potion buffs last 50% longer"},
    {Unlock::ChargedSwing, sk(RpgSkill::Combat), 10, "Charged Swing", "hold attack 0.6 s for a double-damage swing"},
    {Unlock::Parry, sk(RpgSkill::Combat), 30, "Parry", "attack just as a foe touches you: no damage, foe stunned 1 s"},
    {Unlock::CalmSpirits, sk(RpgSkill::Spiritcraft), 1, "Calm Spirits", "calm a wandering ghost into a spirit villager"},
    {Unlock::EnchantSoil, sk(RpgSkill::Spiritcraft), 1, "Enchant Soil", "pour a Sap Flask on tilled soil to grow glyphs"},
};
constexpr int kMilestoneCount = static_cast<int>(sizeof(kMilestones) / sizeof(kMilestones[0]));

inline const Milestone& milestone(Unlock u) {
    for (const Milestone& m : kMilestones)
        if (m.unlock == u) return m;
    return kMilestones[0];
}
// `levels` is indexed by SkillIdx (0..kAllSkillCount-1).
inline bool hasUnlock(Unlock u, const int levels[kAllSkillCount]) {
    const Milestone& m = milestone(u);
    return levels[m.skill] >= m.level;
}

// Milestone numbers.
constexpr int kSeedSavePct = 20;
constexpr int kBumperCropPct = 5;
constexpr int kGeodeGemPct = 5;
constexpr int kGlyphSenseMulPct = 150;
constexpr int kWildHoneyPct = 15;
constexpr float kDodgeStamina = 15.0f;
constexpr float kDodgeInvulnSec = 0.3f;
constexpr float kDodgeTiles = 1.5f;
constexpr float kLongStrideDrainMul = 0.75f;
constexpr float kHoldBreathSec = 6.0f;
constexpr int kDistillingBuffPct = 150;
constexpr float kChargedSwingSec = 0.6f;
constexpr int kChargedSwingMul = 2;
constexpr float kParryWindowSec = 0.2f;

// =============================================================================
// Phase 6-7: Wildcraft magic (tables in magic.cpp)
// =============================================================================
constexpr float kSapBase = 20.0f;
constexpr float kSapPerSpiritLevel = 2.0f;
constexpr float kSapRegenPerSec = 0.2f;     // 1 Sap per 5 s of play
constexpr float kShrineSapRegenMul = 2.0f;  // inside a restored shrine's grove
constexpr int kShrineGroveRadius = 10;
constexpr float kSapFlaskRestore = 10.0f;
constexpr float kSapTinctureRestore = 25.0f;
constexpr float kPhilosophersSapBonus = 10.0f; // permanent max Sap...
constexpr int kPhilosophersSapMaxUses = 3;     // ...up to three times
constexpr int32_t kSapTapIntervalSec = 420;    // a Sap Tap fills a flask, beehive-style

// Glyph plots grow like crops: 4 stages on growth_timer, and a fed plot
// (Glyph Fertilizer) counts elapsed time at 1.5x - the watering-can rule.
constexpr int kGlyphStages = 4;
constexpr int kGlyphFedNum = 3;
constexpr int kGlyphFedDen = 2;

// Spell ranks: harvests of that glyph needed (cumulative) and Spiritcraft
// levels above the spell's base requirement.
constexpr int kRankHarvests[3] = {1, 3, 8};
constexpr int kRankLevelOffset[3] = {0, 10, 25};

// Bloom's Quicken: a SEEDLING (stage 0) crop's growth counts double, once
// per crop, for its whole life. Bonuses add: plain 100%, watered +50%,
// quickened +100% (2.5x for both). Because only stage-0 crops take it -
// elapsed < one stage - even 2.5x can't carry a crop past stage 2 at the
// moment of casting: it never ripens anything instantly.
constexpr int kGrowthBasePct = 100;
constexpr int kGrowthWateredPct = 50; // matches crop.cpp's existing 1.5x
constexpr int kGrowthQuickenPct = 100;

// Ember's Stoke: the next N Forge crafts burn spirit-fire instead of Coal.
// Frost's Preserve: for 10 minutes, every food/potion buff you gain lasts
// power% as long.
constexpr float kPreserveWindowSec = 600.0f;

// --- Spirit villagers (tables in spirits.cpp) ----------------------------------
// Homes the player builds house calmed spirits: Hut 1, Cottage 2, Manor 3.
constexpr int kSpiritsPerHut = 1;
constexpr int kSpiritsPerCottage = 2;
constexpr int kSpiritsPerManor = 3;
// A wandering ghost may appear on each night spawn check (instead of, not
// as well as, a night foe) in a place its kind haunts.
constexpr int kWanderingSpiritPct = 3;
constexpr int kCalmSapCost = 5;
constexpr int kXpCalmSpirit = 20;
// One open request per spirit; the next one comes this long (wall clock)
// after the last was answered. Requests never expire.
constexpr int32_t kSpiritRequestCooldownSec = 900;
constexpr int kXpRequestBase = 15;    // Spiritcraft XP per answered request...
constexpr int kXpRequestPerTier = 10; // ...+10 per request tier
constexpr int kTrustPerTier = 3;      // request tier = min(2, trust / 3)
constexpr int kRequestRewardSapFlasks = 2; // when a spirit has nothing to teach

// The Ancient Tree's heart: every boss's shard and a rank-2 spell in every
// school, at Spiritcraft 75.
constexpr int kHeartSpiritReq = 75;
constexpr int kHeartMinRank = 2;

} // namespace rpg
} // namespace core
