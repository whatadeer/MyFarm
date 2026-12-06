#include "core/magic.h"

#include "core/growth_timer.h"

namespace core {
namespace rpg {

namespace {

constexpr Climate kAny = kAnyClimate;

const SpellDef kSpells[kSpellCount] = {
    // --- Bloom (meadow) ---
    {kSpellQuicken, "Quicken", School::Bloom, Activity::ForageBloom, Climate::Meadow, 5,
     6, 120, 5, {1, 2, 3}, "crops within {power} tiles advance one growth stage"},
    {kSpellMend, "Mend", School::Bloom, Activity::ForageBush, Climate::Meadow, 3,
     4, 150, 8, {2, 3, 4}, "heal {power} HP"},
    {kSpellThornwall, "Thornwall", School::Bloom, Activity::ForageBush, Climate::Cherry, 4,
     8, 240, 20, {3, 5, 7}, "a hedge {power} tiles long blocks foes for 60 s"},
    {kSpellVerdantBurst, "Verdant Burst", School::Bloom, Activity::BossDrop, kAny, 100,
     12, 480, 40, {3, 5, 7}, "{power} Bloom damage to every foe within 3 tiles, rooted 2 s"},
    // --- Frost (Snowlands) ---
    {kSpellFrostbolt, "Frostbolt", School::Frost, Activity::Fish, Climate::Snow, 6,
     4, 150, 20, {2, 3, 4}, "bolt: {power} Frost damage and 2 s slow"},
    {kSpellIceBridge, "Ice Bridge", School::Frost, Activity::MineRock, Climate::Snow, 4,
     6, 180, 25, {4, 7, 10}, "freeze {power} water tiles ahead, walkable for 120 s"},
    {kSpellChillWard, "Chill Ward", School::Frost, Activity::ChopTree, Climate::Snow, 3,
     8, 300, 30, {180, 300, 480}, "immune to cold for {power} s"},
    {kSpellBlizzard, "Blizzard", School::Frost, Activity::BossDrop, kAny, 100,
     14, 600, 55, {4, 6, 8}, "{power} Frost damage to every foe within 4 tiles, frozen 3 s"},
    // --- Ember (campfire / pine country) ---
    {kSpellKindle, "Kindle", School::Ember, Activity::CookDish, kAny, 5,
     5, 120, 35, {120, 180, 300}, "a campfire burns where you stand for {power} s"},
    {kSpellHearthGlow, "Hearth Glow", School::Ember, Activity::MineRock, Climate::Pine, 4,
     4, 180, 38, {300, 480, 720}, "warmth to full and Warmed for {power} s"},
    {kSpellFireball, "Fireball", School::Ember, Activity::ChopTree, Climate::Pine, 3,
     7, 300, 42, {3, 5, 7}, "bolt: {power} Ember damage, bursts for half in 1 tile"},
    {kSpellPhoenixAsh, "Phoenix Ash", School::Ember, Activity::BossDrop, kAny, 100,
     18, 720, 65, {50, 75, 100}, "next knockout revives in place at {power}% HP"},
    // --- Hollow (fall / graves) ---
    {kSpellShadeStep, "Shade Step", School::Hollow, Activity::ForageMushroom, Climate::Fall, 4,
     5, 150, 50, {3, 4, 5}, "dash {power} tiles, untouchable while moving"},
    {kSpellGraveSight, "Grave Sight", School::Hollow, Activity::DigHole, Climate::Fall, 5,
     6, 240, 52, {8, 12, 16}, "ore, treasure and graves within {power} tiles glow for 60 s"},
    {kSpellSoulHarvest, "Soul Harvest", School::Hollow, Activity::KillNightFoe, kAny, 4,
     10, 360, 56, {5, 8, 12}, "the next {power} kills drop double"},
    {kSpellWither, "Wither", School::Hollow, Activity::BossDrop, kAny, 100,
     12, 720, 75, {4, 6, 8}, "1 Hollow damage per second for {power} s"},
};

const ShrineDef kShrines[kSchoolCount] = {
    {"Bloom Shrine", School::Bloom, Climate::Meadow, 5, 4,
     {{kItemWood, 20}, {kItemBerries, 10}, {kItemHoney, 5}, {kRpgSapFlask, 3}}, 0},
    {"Frost Shrine", School::Frost, Climate::Snow, 20, 4,
     {{kItemStone, 30}, {kItemFishMed, 5}, {kItemDiamond, 4}, {kRpgSapFlask, 3}}, 1},
    {"Ember Shrine", School::Ember, Climate::Pine, 35, 4,
     {{kItemCoal, 15}, {kRpgCopperBar, 10}, {kItemRuby, 4}, {kRpgSapFlask, 3}}, 2},
    {"Hollow Shrine", School::Hollow, Climate::Fall, 50, 4,
     {{kItemMushroom, 10}, {kRpgGoldBar, 5}, {kItemAmethyst, 4}, {kRpgSapFlask, 3}}, 3},
};

constexpr int kWardenBoss = 4;

int rankLevelReq(const SpellDef& d, int rank) { // rank 1..3
    int req = d.spiritReq + kRankLevelOffset[rank - 1];
    return req > 100 ? 100 : req;
}

} // namespace

const SpellDef& spellDef(SpellId s) { return kSpells[s < kSpellCount ? s : 0]; }

float maxSap(const MagicState& m, int spiritLevel) {
    if (spiritLevel < 1) spiritLevel = 1;
    return kSapBase + kSapPerSpiritLevel * static_cast<float>(spiritLevel - 1) +
           kPhilosophersSapBonus * static_cast<float>(m.sapBonusUses);
}

void restoreSap(MagicState& m, int spiritLevel, float amount) {
    float cap = maxSap(m, spiritLevel);
    m.sap += amount;
    if (m.sap > cap) m.sap = cap;
    if (m.sap < 0.0f) m.sap = 0.0f;
}

void regenSap(MagicState& m, int spiritLevel, float dt, bool inShrineGrove) {
    if (dt <= 0.0f) return;
    float rate = kSapRegenPerSec * (inShrineGrove ? kShrineSapRegenMul : 1.0f);
    restoreSap(m, spiritLevel, rate * dt);
}

bool drinkPhilosophersSap(MagicState& m) {
    if (m.sapBonusUses >= kPhilosophersSapMaxUses) return false;
    m.sapBonusUses++;
    return true;
}

ItemId rollGlyphSeed(Activity a, Climate where, uint32_t& rng) {
    if (a == Activity::BossDrop) return kItemNone;
    for (const SpellDef& d : kSpells) {
        if (d.seedFrom != a) continue;
        if (d.seedClimate != kAny && d.seedClimate != where) continue;
        if (static_cast<int>(rpgRand(rng) % 100) < d.seedChancePct) return glyphSeedFor(d.id);
    }
    return kItemNone;
}

PlantResult canPlantGlyph(const MagicState& m, SpellId s, int spiritLevel, bool soilEnchanted) {
    if (!soilEnchanted) return PlantResult::NotEnchanted;
    const SpellDef& d = spellDef(s);
    if (!schoolUnlocked(m, d.school)) return PlantResult::SchoolLocked;
    if (spiritLevel < d.spiritReq) return PlantResult::LevelTooLow;
    return PlantResult::Ok;
}

int glyphStage(const GlyphPlot& p, int64_t now) {
    int64_t elapsed = elapsedSeconds(p.plantedAt, now);
    if (p.fed) elapsed = elapsed * kGlyphFedNum / kGlyphFedDen;
    // Same clamp as growth_timer's stageFromElapsed, on the scaled elapsed.
    return stageFromElapsed(0, elapsed, spellDef(p.spell).secPerStage, kGlyphStages);
}

bool glyphMature(const GlyphPlot& p, int64_t now) { return glyphStage(p, now) >= kGlyphStages - 1; }

int spellRank(const MagicState& m, SpellId s, int spiritLevel) {
    const SpellDef& d = spellDef(s);
    int rank = 0;
    for (int r = 1; r <= 3; r++) {
        if (m.harvests[s] < kRankHarvests[r - 1]) break;
        if (spiritLevel < rankLevelReq(d, r)) break;
        rank = r;
    }
    return rank;
}

HarvestResult harvestGlyph(MagicState& m, const GlyphPlot& p, int64_t now, int spiritLevel) {
    HarvestResult h;
    if (!glyphMature(p, now)) return h;
    h.ok = true;
    h.rankBefore = spellRank(m, p.spell, spiritLevel);
    if (m.harvests[p.spell] < 255) m.harvests[p.spell]++;
    h.rankAfter = spellRank(m, p.spell, spiritLevel);
    h.xp = kXpGlyphHarvest[p.spell % 4];
    return h;
}

CastResult castSpell(MagicState& m, SpellId s, int spiritLevel) {
    CastResult c;
    int rank = spellRank(m, s, spiritLevel);
    if (rank == 0) return c;
    const SpellDef& d = spellDef(s);
    if (m.sap < static_cast<float>(d.sapCost)) return c;
    m.sap -= static_cast<float>(d.sapCost);
    c.ok = true;
    c.power = d.power[rank - 1];
    c.xp = d.sapCost;
    return c;
}

const ShrineDef& shrineDef(School s) {
    int i = static_cast<int>(s);
    return kShrines[i < kSchoolCount ? i : 0];
}

RestoreResult restoreShrine(MagicState& m, School s, ItemBag& bag, int spiritLevel) {
    if (schoolUnlocked(m, s)) return RestoreResult::AlreadyRestored;
    const ShrineDef& d = shrineDef(s);
    if (spiritLevel < d.spiritReq) return RestoreResult::LevelTooLow;
    for (int i = 0; i < d.costCount; i++)
        if (countOf(bag, d.cost[i].item) < d.cost[i].count) return RestoreResult::MissingOffering;
    for (int i = 0; i < d.costCount; i++) take(bag, d.cost[i].item, d.cost[i].count);
    m.schoolsUnlocked = static_cast<uint8_t>(m.schoolsUnlocked | (1u << static_cast<int>(s)));
    return RestoreResult::Ok;
}

bool canSummonBoss(const MagicState& m, int boss, int64_t now) {
    if (boss < 0 || boss > kWardenBoss) return false;
    if (boss == kWardenBoss) return m.heartAwakened && !((m.bossesDefeated >> kWardenBoss) & 1);
    if (!schoolUnlocked(m, static_cast<School>(boss))) return false;
    if (!((m.bossesDefeated >> boss) & 1)) return true;
    return elapsedAtLeast(m.bossLastKill[boss], now, kBossRematchSec);
}

bool recordBossKill(MagicState& m, int boss, int64_t now) {
    if (boss < 0 || boss > kWardenBoss) return false;
    bool first = !((m.bossesDefeated >> boss) & 1);
    m.bossesDefeated = static_cast<uint8_t>(m.bossesDefeated | (1u << boss));
    m.bossLastKill[boss] = now;
    return first;
}

bool canAwakenHeart(const MagicState& m, const ItemBag& bag, int spiritLevel) {
    if (m.heartAwakened || spiritLevel < kHeartSpiritReq) return false;
    for (ItemId shard = kRpgHeartShardBloom; shard <= kRpgHeartShardHollow; shard++)
        if (countOf(bag, shard) < 1) return false;
    for (int sc = 0; sc < kSchoolCount; sc++) {
        bool ok = false;
        for (const SpellDef& d : kSpells)
            if (static_cast<int>(d.school) == sc && spellRank(m, d.id, spiritLevel) >= kHeartMinRank)
                ok = true;
        if (!ok) return false;
    }
    return true;
}

bool awakenHeart(MagicState& m, ItemBag& bag, int spiritLevel) {
    if (!canAwakenHeart(m, bag, spiritLevel)) return false;
    for (ItemId shard = kRpgHeartShardBloom; shard <= kRpgHeartShardHollow; shard++)
        take(bag, shard, 1);
    m.heartAwakened = true;
    return true;
}

} // namespace rpg
} // namespace core
