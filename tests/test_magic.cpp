// Host-native tests for core/magic: Sap, glyph seeds and plots, spell
// ranks and casting, shrines, bosses and the Ancient Heart (rpg.md 6-7).
#include "core/magic.h"

#include <cmath>

#include "core/skills.h"
#include "minitest.h"
#include "bag_helper.h"

using namespace core::rpg;

static void unlockAll(MagicState& m) { m.schoolsUnlocked = 0x0F; }

static void test_spell_table() {
    int perSchool[kSchoolCount] = {};
    for (int i = 0; i < kSpellCount; i++) {
        const SpellDef& d = spellDef(static_cast<SpellId>(i));
        CHECK(d.id == i);
        CHECK(static_cast<int>(d.school) == i / 4); // four per school, in order
        perSchool[static_cast<int>(d.school)]++;
        CHECK(d.sapCost > 0 && d.secPerStage > 0);
        CHECK(d.power[0] < d.power[1] && d.power[1] < d.power[2]);
        CHECK(d.spiritReq >= 1 && d.spiritReq <= 100);
        // The capstone of each school is the boss drop.
        CHECK((i % 4 == 3) == (d.seedFrom == Activity::BossDrop));
    }
    for (int s = 0; s < kSchoolCount; s++) CHECK(perSchool[s] == 4);
    // A school's spells never ask for less than its shrine.
    for (int i = 0; i < kSpellCount; i++) {
        const SpellDef& d = spellDef(static_cast<SpellId>(i));
        CHECK(d.spiritReq >= shrineDef(d.school).spiritReq);
    }
}

static void test_sap_pool() {
    MagicState m;
    CHECK(maxSap(m, 1) == kSapBase);
    CHECK(maxSap(m, 11) == kSapBase + 20.0f);
    m.sap = 0.0f;
    regenSap(m, 1, 10.0f, false);
    CHECK(std::fabs(m.sap - 2.0f) < 0.001f);
    regenSap(m, 1, 10.0f, true);
    CHECK(std::fabs(m.sap - 6.0f) < 0.001f);
    regenSap(m, 1, 1000.0f, false);
    CHECK(m.sap == kSapBase); // capped
    CHECK(drinkPhilosophersSap(m));
    CHECK(drinkPhilosophersSap(m));
    CHECK(drinkPhilosophersSap(m));
    CHECK(!drinkPhilosophersSap(m));
    CHECK(maxSap(m, 1) == kSapBase + 30.0f);
    restoreSap(m, 1, kSapFlaskRestore);
    CHECK(m.sap == kSapBase + 10.0f);
}

static void test_seed_drops() {
    uint32_t rng = 5;
    int quicken = 0, other = 0;
    for (int i = 0; i < 4000; i++) {
        core::ItemId s = rollGlyphSeed(Activity::ForageBloom, Climate::Meadow, rng);
        if (s == glyphSeedFor(kSpellQuicken)) quicken++;
        else if (s != core::kItemNone) other++;
    }
    CHECK(quicken > 140 && quicken < 260); // 5%
    CHECK(other == 0);
    // Wrong biome: nothing.
    for (int i = 0; i < 500; i++)
        CHECK(rollGlyphSeed(Activity::ForageBloom, Climate::Snow, rng) == core::kItemNone);
    // Kindle drops from cooking anywhere.
    bool kindle = false;
    for (int i = 0; i < 500; i++)
        if (rollGlyphSeed(Activity::CookDish, Climate::Snow, rng) == glyphSeedFor(kSpellKindle))
            kindle = true;
    CHECK(kindle);
    CHECK(rollGlyphSeed(Activity::BossDrop, Climate::Meadow, rng) == core::kItemNone);
    CHECK(isGlyphSeed(glyphSeedFor(kSpellMirrorBind)) &&
          spellOfSeed(glyphSeedFor(kSpellMirrorBind)) == kSpellMirrorBind);
}

static void test_planting_gates() {
    MagicState m;
    CHECK(canPlantGlyph(m, kSpellQuicken, 10, false) == PlantResult::NotEnchanted);
    CHECK(canPlantGlyph(m, kSpellQuicken, 10, true) == PlantResult::SchoolLocked);
    m.schoolsUnlocked = 1; // Bloom
    CHECK(canPlantGlyph(m, kSpellQuicken, 10, true) == PlantResult::Ok);
    CHECK(canPlantGlyph(m, kSpellVerdantBurst, 39, true) == PlantResult::LevelTooLow);
    CHECK(canPlantGlyph(m, kSpellFrostbolt, 99, true) == PlantResult::SchoolLocked);
}

static void test_glyph_growth_follows_the_crop_rule() {
    GlyphPlot p;
    p.spell = kSpellQuicken; // 120 s per stage
    p.plantedAt = 1000;
    CHECK(glyphStage(p, 1000) == 0);
    CHECK(glyphStage(p, 1119) == 0);
    CHECK(glyphStage(p, 1120) == 1);
    CHECK(!glyphMature(p, 1359));
    CHECK(glyphMature(p, 1360));
    CHECK(glyphStage(p, 999999) == kGlyphStages - 1);
    CHECK(glyphStage(p, 0) == 0); // clock went backwards
    p.fed = true; // 1.5x: matures at 240 s instead of 360
    CHECK(!glyphMature(p, 1239));
    CHECK(glyphMature(p, 1240));
}

static void test_harvests_rank_spells() {
    MagicState m;
    unlockAll(m);
    GlyphPlot p;
    p.spell = kSpellMend; // spiritReq 8
    p.plantedAt = 0;
    int64_t ripe = 3 * spellDef(kSpellMend).secPerStage;
    CHECK(spellRank(m, kSpellMend, 50) == 0);
    HarvestResult h = harvestGlyph(m, p, ripe - 1, 50);
    CHECK(!h.ok);
    h = harvestGlyph(m, p, ripe, 50);
    CHECK(h.ok && h.rankBefore == 0 && h.rankAfter == 1);
    CHECK(h.xp == kXpGlyphHarvest[1]);
    harvestGlyph(m, p, ripe, 50);
    h = harvestGlyph(m, p, ripe, 50);
    CHECK(h.rankAfter == 2);
    // Rank 2 also needs the level: Mend 8 + 10.
    CHECK(spellRank(m, kSpellMend, 17) == 1);
    CHECK(spellRank(m, kSpellMend, 18) == 2);
    for (int i = 0; i < 5; i++) harvestGlyph(m, p, ripe, 50);
    CHECK(m.harvests[kSpellMend] == 8);
    CHECK(spellRank(m, kSpellMend, 32) == 2);
    CHECK(spellRank(m, kSpellMend, 33) == 3);
    // Rank requirements cap at 100: Mirror Bind (75) rank 3 is reachable.
    m.harvests[kSpellMirrorBind] = 8;
    CHECK(spellRank(m, kSpellMirrorBind, 100) == 3);
}

static void test_casting() {
    MagicState m;
    unlockAll(m);
    m.harvests[kSpellFrostbolt] = 3;
    m.sap = 10.0f;
    CastResult c = castSpell(m, kSpellFireball, 99); // not known
    CHECK(!c.ok && m.sap == 10.0f);
    c = castSpell(m, kSpellFrostbolt, 30); // rank 2
    CHECK(c.ok && c.power == 3 && c.xp == 4);
    CHECK(m.sap == 6.0f);
    castSpell(m, kSpellFrostbolt, 30);
    c = castSpell(m, kSpellFrostbolt, 30);
    CHECK(!c.ok && m.sap == 2.0f); // out of Sap
}

static void test_shrine_restoration() {
    MagicState m;
    ItemBag bag = bagOf({{core::kItemWood, 25},
                   {core::kItemBerries, 10},
                   {core::kItemHoney, 5},
                   {kRpgSapFlask, 2}});
    CHECK(restoreShrine(m, School::Bloom, bag, 4) == RestoreResult::LevelTooLow);
    CHECK(restoreShrine(m, School::Bloom, bag, 5) == RestoreResult::MissingOffering);
    CHECK(countOf(bag, core::kItemWood) == 25);
    give(bag, kRpgSapFlask, 1);
    CHECK(restoreShrine(m, School::Bloom, bag, 5) == RestoreResult::Ok);
    CHECK(schoolUnlocked(m, School::Bloom));
    CHECK(!schoolUnlocked(m, School::Frost));
    CHECK(countOf(bag, core::kItemWood) == 5);
    CHECK(countOf(bag, kRpgSapFlask) == 0);
    // Restoring hands over the school's first glyph seed.
    CHECK(countOf(bag, glyphSeedFor(kSpellQuicken)) == 1);
    for (int sc = 0; sc < kSchoolCount; sc++)
        CHECK(spellDef(firstSpellOf(static_cast<School>(sc))).school == static_cast<School>(sc));
    CHECK(restoreShrine(m, School::Bloom, bag, 5) == RestoreResult::AlreadyRestored);
    // Shrine levels climb Bloom < Frost < Ember < Hollow.
    for (int s = 1; s < kSchoolCount; s++)
        CHECK(shrineDef(static_cast<School>(s)).spiritReq >
              shrineDef(static_cast<School>(s - 1)).spiritReq);
}

static void test_bosses_wake_with_their_shrine() {
    MagicState m;
    CHECK(!canSummonBoss(m, 0, 100));
    m.schoolsUnlocked = 1;
    CHECK(canSummonBoss(m, 0, 100));
    CHECK(!canSummonBoss(m, 1, 100));
    CHECK(recordBossKill(m, 0, 100));  // first kill: shard
    CHECK(!canSummonBoss(m, 0, 101));  // resting
    CHECK(canSummonBoss(m, 0, 100 + kBossRematchSec));
    CHECK(!recordBossKill(m, 0, 5000)); // rematch: no second shard
    CHECK(!canSummonBoss(m, 4, 0));     // Warden needs the heart
}

static void test_ancient_heart() {
    MagicState m;
    unlockAll(m);
    ItemBag bag = bagOf({{kRpgHeartShardBloom, 1}, {kRpgHeartShardFrost, 1},
                   {kRpgHeartShardEmber, 1}});
    // A rank-2 spell in each school.
    m.harvests[kSpellMend] = 3;
    m.harvests[kSpellFrostbolt] = 3;
    m.harvests[kSpellKindle] = 3;
    m.harvests[kSpellShadeStep] = 3;
    CHECK(!canAwakenHeart(m, bag, 80)); // missing the Hollow shard
    give(bag, kRpgHeartShardHollow, 1);
    CHECK(!canAwakenHeart(m, bag, 74)); // Spiritcraft 75
    CHECK(canAwakenHeart(m, bag, 80));
    m.harvests[kSpellShadeStep] = 1; // Hollow only rank 1
    CHECK(!canAwakenHeart(m, bag, 80));
    m.harvests[kSpellShadeStep] = 3;
    CHECK(awakenHeart(m, bag, 80));
    CHECK(m.heartAwakened);
    CHECK(countOf(bag, kRpgHeartShardBloom) == 0);
    CHECK(canSummonBoss(m, 4, 0));
    CHECK(!awakenHeart(m, bag, 80));
}

static void test_quicken_never_ripens_instantly() {
    CHECK(cropGrowthPct(false, false) == 100);
    CHECK(cropGrowthPct(true, false) == 150);
    CHECK(cropGrowthPct(false, true) == 200);
    CHECK(cropGrowthPct(true, true) == 250);
    // Watered-only matches crop.cpp's existing 1.5x rule.
    CHECK(boostedCropStage(0, 120, 90, 4, true, false) == 2); // 180 s effective
    // Only seedlings, once.
    CHECK(canQuicken(0, false));
    CHECK(!canQuicken(0, true));
    CHECK(!canQuicken(1, false));
    // Worst case: cast at the last second of stage 0, watered too: still
    // short of ripe at the moment of casting.
    for (int32_t sps = 45; sps <= 360; sps += 15) {
        int64_t t = sps - 1;
        CHECK(boostedCropStage(0, t, sps, 4, true, true) < 3);
    }
    // ...and it does ripen sooner afterwards: 2x on its own.
    CHECK(boostedCropStage(0, 135, 90, 4, false, true) == 3);
    CHECK(boostedCropStage(0, 135, 90, 4, false, false) == 1);
}

static void test_stoke_charges_and_mirror() {
    MagicState m;
    unlockAll(m);
    m.harvests[kSpellStoke] = 3;
    m.sap = 50.0f;
    CastResult c = castSpell(m, kSpellStoke, 48); // rank 2
    CHECK(c.ok && c.power == 6 && m.stokeCharges == 6);
    // The Clone Mirror is the top of the Hollow school.
    CHECK(!canBuildCloneMirror(m, 100, 100));
    CHECK(cloneWorkRadius(m, 100) == 0);
    m.harvests[kSpellMirrorBind] = 1;
    CHECK(!canBuildCloneMirror(m, 100, 99)); // Building 100 still needed
    CHECK(canBuildCloneMirror(m, 100, 100));
    CHECK(cloneWorkRadius(m, 100) == 6);
    m.harvests[kSpellMirrorBind] = 8;
    CHECK(cloneWorkRadius(m, 100) == 10); // today's kCloneWorkRadius at full rank
    CHECK(spellDef(kSpellHollowHelper).school == School::Hollow);
}

static void test_restored_biomes() {
    MagicState m;
    CHECK(!biomeRestored(m, Climate::Meadow));
    CHECK(rareSpawnPct(m, Climate::Cherry) == 100);
    m.schoolsUnlocked = 1; // Bloom heals the whole heartland
    CHECK(biomeRestored(m, Climate::Meadow) && biomeRestored(m, Climate::Birch) &&
          biomeRestored(m, Climate::Cherry));
    CHECK(rareSpawnPct(m, Climate::Cherry) == kRestoredRareSpawnPct);
    CHECK(!biomeRestored(m, Climate::Fall));
    CHECK(schoolOfClimate(Climate::Snow) == School::Frost);
    CHECK(schoolOfClimate(Climate::Pine) == School::Ember);
    CHECK(schoolOfClimate(Climate::Fall) == School::Hollow);
}

static void test_unlock_pacing_on_the_real_curve() {
    // Sanity on core::levelForXp: the first shrine is an evening's work,
    // the Ancient Heart a long-term goal.
    uint32_t xp = 0;
    int lvl = 1;
    while (lvl < 5) lvl = core::levelForXp(++xp);
    CHECK(xp < 250);
    while (lvl < kHeartSpiritReq) lvl = core::levelForXp(++xp);
    CHECK(xp > 20000);
}

int main() {
    printf("test_magic:\n");
    RUN(test_spell_table);
    RUN(test_sap_pool);
    RUN(test_seed_drops);
    RUN(test_planting_gates);
    RUN(test_glyph_growth_follows_the_crop_rule);
    RUN(test_harvests_rank_spells);
    RUN(test_casting);
    RUN(test_shrine_restoration);
    RUN(test_bosses_wake_with_their_shrine);
    RUN(test_ancient_heart);
    RUN(test_quicken_never_ripens_instantly);
    RUN(test_stoke_charges_and_mirror);
    RUN(test_restored_biomes);
    RUN(test_unlock_pacing_on_the_real_curve);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
