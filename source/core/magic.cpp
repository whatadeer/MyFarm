#include "core/magic.h"

#include "core/growth_timer.h"

namespace core {
namespace rpg {

namespace {

constexpr Climate kAny = kAnyClimate;

const SpellDef kSpells[kSpellCount] = {
    // --- Bloom (meadow) --- first seed: restoring the Bloom Shrine
    {kSpellQuicken, "Quicken", School::Bloom, Activity::ForageBloom, Climate::Meadow, 5,
     6, 120, 5, {1, 2, 3}, "seedlings within {power} tiles grow 2x for life (once per crop)"},
    {kSpellMend, "Mend", School::Bloom, Activity::ForageBush, Climate::Meadow, 3,
     4, 150, 8, {2, 3, 4}, "heal {power} HP"},
    {kSpellThornwall, "Thornwall", School::Bloom, Activity::ForageBush, Climate::Cherry, 4,
     8, 240, 20, {3, 5, 7}, "a hedge {power} tiles long blocks foes for 60 s"},
    {kSpellVerdantBurst, "Verdant Burst", School::Bloom, Activity::BossDrop, kAny, 100,
     12, 480, 40, {3, 5, 7}, "{power} Bloom damage to every foe within 3 tiles, rooted 2 s"},
    // --- Frost (Snowlands) --- first seed: restoring the Frost Shrine
    {kSpellFrostbolt, "Frostbolt", School::Frost, Activity::Fish, Climate::Snow, 6,
     4, 150, 20, {2, 3, 4}, "bolt: {power} Frost damage and 2 s slow"},
    {kSpellPreserve, "Preserve", School::Frost, Activity::MineRock, Climate::Snow, 4,
     6, 180, 25, {150, 175, 200}, "for 10 min, food and potion buffs last {power}% as long"},
    {kSpellChillWard, "Chill Ward", School::Frost, Activity::ChopTree, Climate::Snow, 3,
     8, 300, 30, {180, 300, 480}, "immune to cold for {power} s"},
    {kSpellBlizzard, "Blizzard", School::Frost, Activity::BossDrop, kAny, 100,
     14, 600, 55, {4, 6, 8}, "{power} Frost damage to every foe within 4 tiles, frozen 3 s"},
    // --- Ember (campfire / pine country) --- first seed: the Ember Shrine
    {kSpellKindle, "Kindle", School::Ember, Activity::CookDish, kAny, 5,
     5, 120, 35, {120, 180, 300}, "a campfire burns where you stand for {power} s (a safe zone)"},
    {kSpellStoke, "Stoke", School::Ember, Activity::MineRock, Climate::Pine, 4,
     4, 180, 38, {3, 6, 10}, "the next {power} Forge crafts need no Coal"},
    {kSpellFireball, "Fireball", School::Ember, Activity::ChopTree, Climate::Pine, 3,
     7, 300, 42, {3, 5, 7}, "bolt: {power} Ember damage, bursts for half in 1 tile"},
    {kSpellPhoenixAsh, "Phoenix Ash", School::Ember, Activity::BossDrop, kAny, 100,
     18, 720, 65, {50, 75, 100}, "next knockout revives in place at {power}% HP"},
    // --- Hollow (fall / graves) --- first seed: the Hollow Shrine
    {kSpellShadeStep, "Shade Step", School::Hollow, Activity::ForageMushroom, Climate::Fall, 4,
     5, 150, 50, {2, 3, 4}, "dash 4 tiles, untouchable; {power} Hollow damage to foes passed through"},
    {kSpellGraveSight, "Grave Sight", School::Hollow, Activity::DigHole, Climate::Fall, 5,
     6, 240, 52, {8, 12, 16}, "ore, treasure and graves within {power} tiles glow for 60 s"},
    {kSpellHollowHelper, "Hollow Helper", School::Hollow, Activity::KillNightFoe, kAny, 4,
     10, 360, 56, {120, 240, 480}, "a shade double works one task (4-tile radius) for {power} s"},
    {kSpellMirrorBind, "Mirror Bind", School::Hollow, Activity::BossDrop, kAny, 100,
     20, 720, 75, {6, 8, 10}, "binds a spirit in the Clone Mirror; it works a {power}-tile radius. Cast: call it to you"},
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

School schoolOfClimate(Climate c) {
    switch (c) {
        case Climate::Snow: return School::Frost;
        case Climate::Pine: return School::Ember;
        case Climate::Fall: return School::Hollow;
        default: return School::Bloom;
    }
}

bool biomeRestored(const MagicState& m, Climate c) { return schoolUnlocked(m, schoolOfClimate(c)); }

int rareSpawnPct(const MagicState& m, Climate c) {
    return biomeRestored(m, c) ? kRestoredRareSpawnPct : 100;
}

int cropGrowthPct(bool watered, bool quickened) {
    return kGrowthBasePct + (watered ? kGrowthWateredPct : 0) + (quickened ? kGrowthQuickenPct : 0);
}

int boostedCropStage(int64_t plantedAt, int64_t now, int32_t secPerStage, int numStages,
                     bool watered, bool quickened) {
    int64_t elapsed = elapsedSeconds(plantedAt, now) * cropGrowthPct(watered, quickened) / 100;
    return stageFromElapsed(0, elapsed, secPerStage, numStages);
}

bool canQuicken(int stageNow, bool alreadyQuickened) { return stageNow == 0 && !alreadyQuickened; }

bool canBuildCloneMirror(const MagicState& m, int spiritLevel, int buildingLevel) {
    return buildingLevel >= milestone(Unlock::CloneMirror).level &&
           spellRank(m, kSpellMirrorBind, spiritLevel) >= 1;
}

int cloneWorkRadius(const MagicState& m, int spiritLevel) {
    int r = spellRank(m, kSpellMirrorBind, spiritLevel);
    return r == 0 ? 0 : spellDef(kSpellMirrorBind).power[r - 1];
}

SpellId firstSpellOf(School s) {
    int i = static_cast<int>(s);
    return static_cast<SpellId>((i < kSchoolCount ? i : 0) * 4);
}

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
    if (s == kSpellStoke) m.stokeCharges = static_cast<int16_t>(m.stokeCharges + c.power);
    return c;
}

const ShrineDef& shrineDef(School s) {
    int i = static_cast<int>(s);
    return kShrines[i < kSchoolCount ? i : 0];
}

RestoreResult restoreShrine(MagicState& m, School s, ItemBag& bag, int spiritLevel, int* overflow) {
    if (schoolUnlocked(m, s)) return RestoreResult::AlreadyRestored;
    const ShrineDef& d = shrineDef(s);
    if (spiritLevel < d.spiritReq) return RestoreResult::LevelTooLow;
    for (int i = 0; i < d.costCount; i++)
        if (countOf(bag, d.cost[i].item) < d.cost[i].count) return RestoreResult::MissingOffering;
    for (int i = 0; i < d.costCount; i++) take(bag, d.cost[i].item, d.cost[i].count);
    m.schoolsUnlocked = static_cast<uint8_t>(m.schoolsUnlocked | (1u << static_cast<int>(s)));
    int lost = give(bag, glyphSeedFor(firstSpellOf(s)), 1);
    if (overflow) *overflow = lost;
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
