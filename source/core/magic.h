#pragma once

#include <cstdint>

#include "core/rpg_balance.h"

// Phases 6-7, Wildcraft magic: spells are GROWN. A glyph seed planted in
// enchanted soil grows on real wall-clock time like a crop; harvesting the
// grown glyph teaches its spell (rank 1), and further harvests rank it up.
// Casting spends Sap, the mana pool. Each school's seeds only take root
// once its shrine is restored, which also wakes that biome's boss.

namespace core {
namespace rpg {

// Where glyph seeds turn up.
enum class Activity : uint8_t {
    ForageBloom,
    ForageBush,
    ForageMushroom,
    Fish,
    MineRock,
    ChopTree,
    CookDish,
    DigHole,
    KillNightFoe,
    BossDrop,
};
constexpr Climate kAnyClimate = static_cast<Climate>(255);

struct SpellDef {
    SpellId id;
    const char* name;
    School school;
    Activity seedFrom;   // the activity that can drop its glyph seed...
    Climate seedClimate; // ...in this climate (kAnyClimate = anywhere)
    int seedChancePct;   // per action (bosses: 100)
    int sapCost;
    int32_t secPerStage; // 4 stages; mature after 3 * secPerStage
    int spiritReq;       // Spiritcraft for rank 1 (ranks 2/3 add kRankLevelOffset)
    int power[3];        // effect magnitude by rank - meaning per spell, see rpg.md
    const char* effect;  // one-line description with {power}
};
const SpellDef& spellDef(SpellId s);

// Persists in the save.
struct MagicState {
    float sap = kSapBase;
    uint8_t schoolsUnlocked = 0;  // bit per School (shrine restored)
    uint8_t bossesDefeated = 0;   // bit per Boss 0..4
    uint8_t harvests[kSpellCount] = {};
    uint8_t sapBonusUses = 0;     // Philosopher's Sap drunk
    int64_t bossLastKill[5] = {}; // for the rematch cooldown
    bool heartAwakened = false;
    int16_t stokeCharges = 0;     // Ember's Stoke: coal-free Forge crafts left
};

inline bool schoolUnlocked(const MagicState& m, School s) {
    return s != School::None && (m.schoolsUnlocked >> static_cast<int>(s)) & 1;
}

// --- The fading land -----------------------------------------------------------
// Each biome belongs to one school; restoring that school's shrine brings
// the biome back (full colour, rare spawns x2, half the night spawns).
// Meadow/Birch/Cherry -> Bloom, Snow -> Frost, Pine -> Ember, Fall -> Hollow.
School schoolOfClimate(Climate c);
bool biomeRestored(const MagicState& m, Climate c);
constexpr int kRestoredRareSpawnPct = 200;
int rareSpawnPct(const MagicState& m, Climate c); // 100 or kRestoredRareSpawnPct

// --- Sap -----------------------------------------------------------------------
float maxSap(const MagicState& m, int spiritLevel);
// dt seconds of play; inShrineGrove doubles the rate.
void regenSap(MagicState& m, int spiritLevel, float dt, bool inShrineGrove);
void restoreSap(MagicState& m, int spiritLevel, float amount);
// Philosopher's Sap: false once the three uses are spent.
bool drinkPhilosophersSap(MagicState& m);

// --- Seeds -----------------------------------------------------------------------
// Roll for a glyph seed after an action; returns the seed item or kItemNone.
// Bosses aren't rolled here (BossDef::glyphSeed always drops).
ItemId rollGlyphSeed(Activity a, Climate where, uint32_t& rng);

// --- Glyph plots -----------------------------------------------------------------
// TODO(rpg-merge): a glyph plot lives on a Tile like a crop (see
// rpg-integration.md for the bit layout); this struct is its logical view.
struct GlyphPlot {
    SpellId spell = kSpellQuicken;
    int64_t plantedAt = 0;
    bool fed = false; // Glyph Fertilizer applied: 1.5x growth
};

enum class PlantResult : uint8_t { Ok, NotEnchanted, SchoolLocked, LevelTooLow };
PlantResult canPlantGlyph(const MagicState& m, SpellId s, int spiritLevel, bool soilEnchanted);

int glyphStage(const GlyphPlot& p, int64_t now); // 0..kGlyphStages-1
bool glyphMature(const GlyphPlot& p, int64_t now);

struct HarvestResult {
    bool ok = false;
    int rankBefore = 0;
    int rankAfter = 0;
    int xp = 0;
};
// Harvest a mature plot: counts toward the spell's rank.
HarvestResult harvestGlyph(MagicState& m, const GlyphPlot& p, int64_t now, int spiritLevel);

// --- Bloom's Quicken on crops ---------------------------------------------------
// Growth rate in percent: 100 + 50 if watered + 100 if quickened.
int cropGrowthPct(bool watered, bool quickened);
// The crop stage formula with both bonuses (replaces crop.cpp's 1.5x rule
// at merge; identical when not quickened).
int boostedCropStage(int64_t plantedAt, int64_t now, int32_t secPerStage, int numStages,
                     bool watered, bool quickened);
// Only seedlings (stage 0), once per crop - so Quicken never ripens anything
// on the spot.
bool canQuicken(int stageNow, bool alreadyQuickened);

// --- Casting ---------------------------------------------------------------------
// 0 = not known yet; 1..3. Rank needs both harvests and Spiritcraft level.
int spellRank(const MagicState& m, SpellId s, int spiritLevel);

struct CastResult {
    bool ok = false;
    int power = 0; // the rank's power value
    int xp = 0;    // Spiritcraft XP (= Sap spent)
};
// Spends Sap. Effects that live in MagicState are applied here (Stoke adds
// its charges); every other effect is the caller's, using `power`
// (Preserve -> survival castPreserve, Phoenix Ash -> SurvivalState::phoenixPct,
// Chill Ward -> chillWardSec, Kindle -> a timed fire, ...).
CastResult castSpell(MagicState& m, SpellId s, int spiritLevel);

// --- The Clone Mirror (top of the Hollow school) ---------------------------------
// Building it needs Building 100 AND Mirror Bind learned; its work radius
// is Mirror Bind's power (0 = can't build).
bool canBuildCloneMirror(const MagicState& m, int spiritLevel, int buildingLevel);
int cloneWorkRadius(const MagicState& m, int spiritLevel);

// --- Shrines & the Ancient Heart ------------------------------------------------
struct ShrineDef {
    const char* name;
    School school;
    Climate climate;
    int spiritReq;
    uint8_t costCount;
    struct {
        ItemId item;
        uint8_t count;
    } cost[4];
    uint8_t boss; // Boss index woken by restoring it
};
const ShrineDef& shrineDef(School s);

enum class RestoreResult : uint8_t { Ok, AlreadyRestored, LevelTooLow, MissingOffering };
// The school's first spell: restoring its shrine hands you this glyph seed.
SpellId firstSpellOf(School s);
// Spends the offering, unlocks the school (and wakes its boss), and gives
// the first glyph seed into `bag`.
// `overflow` (nullable) gets 1 when the bag had no room for the seed.
RestoreResult restoreShrine(MagicState& m, School s, ItemBag& bag, int spiritLevel,
                            int* overflow = nullptr);

// Boss summons at its restored shrine; a defeated boss returns after
// kBossRematchSec (drops its glyph seed again, never a second shard).
bool canSummonBoss(const MagicState& m, int boss, int64_t now);
// Records the kill; returns true if this was the first (award the shard).
bool recordBossKill(MagicState& m, int boss, int64_t now);

// The Ancient Tree's heart: all four shards in the bag, a rank >= 2 spell
// in every school, Spiritcraft 75. Spends the shards and wakes the Warden.
bool canAwakenHeart(const MagicState& m, const ItemBag& bag, int spiritLevel);
bool awakenHeart(MagicState& m, ItemBag& bag, int spiritLevel);

} // namespace rpg
} // namespace core
