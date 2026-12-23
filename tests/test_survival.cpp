// Host-native tests for core/survival: hunger, warmth, buffs, the soft
// knockout, and night-threat spawning (rpg.md phase 3).
#include "core/mine_combat.h"
#include "core/survival.h"

#include <cmath>

#include "minitest.h"
#include "bag_helper.h"

using namespace core::rpg;

static bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) < eps; }

// Steps in 1 s ticks, summing HP deltas.
static int run(SurvivalState& s, const Environment& env, int seconds) {
    int hp = 0;
    for (int i = 0; i < seconds; i++) hp += tickSurvival(s, env, 1.0f).hpDelta;
    return hp;
}

static void test_rpg_item_table_is_complete() {
    // Every RPG id has a named row (a short initializer would leave nulls).
    for (int i = 0; i < kRpgItemCount; i++) CHECK(core::kItemTable[kRpgItemBase + i].name != nullptr);
    CHECK_STREQ(core::kItemTable[kRpgCopperBar].name, "Copper Bar");
    CHECK_STREQ(core::kItemTable[kRpgSapTap].name, "Sap Tap");
    CHECK_STREQ(anyItemDef(glyphSeedFor(kSpellMirrorBind))->name, "Mirror Bind Glyph");
    CHECK_STREQ(anyItemDef(kRpgHotSpring)->name, "Hot Spring");
    CHECK_STREQ(anyItemDef(kRpgSeaChowder)->name, "Sea Chowder");
    CHECK_STREQ(anyItemDef(glyphSeedFor(kSpellQuicken))->name, "Quicken Glyph");
    CHECK(anyItemDef(core::kItemWood) != nullptr);
    CHECK(anyItemDef(core::kItemNone) == nullptr);
    // The RPG range is the tail of the real item table.
    CHECK(static_cast<int>(kRpgItemEnd) == static_cast<int>(core::kItemCount));
    CHECK(core::kItemTable[kRpgWoodSword].category == core::ItemCategory::Weapon);
    CHECK(core::kItemTable[kRpgCopperHelm].category == core::ItemCategory::Armour);
    CHECK(core::kItemTable[kRpgBread].category == core::ItemCategory::Food);
}

static void test_fullness_drains_in_forty_minutes() {
    SurvivalState s;
    Environment env;
    run(s, env, 1200);
    CHECK(near(s.fullness, 50.0f, 0.1f));
    run(s, env, 1200);
    CHECK(s.fullness < 0.05f); // float steps: 40 min to (all but) empty
    run(s, env, 5);
    CHECK(s.fullness == 0.0f);
}

static void test_sprinting_burns_faster() {
    SurvivalState a, b;
    Environment walk, sprint;
    sprint.sprinting = true;
    run(a, walk, 600);
    run(b, sprint, 600);
    CHECK(near(100.0f - b.fullness, (100.0f - a.fullness) * kSprintHungerMul, 0.1f));
}

static void test_starving_hurts_every_thirty_seconds() {
    SurvivalState s;
    s.fullness = 0.0f;
    Environment env;
    CHECK(run(s, env, 29) == 0);
    CHECK(run(s, env, 1) == -1);
    CHECK(run(s, env, 60) == -2);
    SurvivalTick t = tickSurvival(s, env, 0.0f);
    CHECK(t.starving && t.hungry);
    CHECK(near(t.staminaRegenMul, kHungryStaminaMul));
}

static void test_well_fed_regenerates() {
    SurvivalState s;
    Environment env;
    // 100 fullness: well fed, +1 HP / 20 s.
    CHECK(run(s, env, 60) == 3);
    s.fullness = 60.0f; // fed but not well fed: +1 / 60 s
    s.regenT = 0.0f;
    CHECK(run(s, env, 60) == 1);
    s.fullness = 40.0f; // no regen
    CHECK(run(s, env, 120) == 0);
}

static void test_meadow_day_keeps_you_warm() {
    SurvivalState s;
    s.warmth = 50.0f;
    Environment env; // meadow, noon
    run(s, env, 20);
    CHECK(near(s.warmth, 60.0f)); // recovers 0.5/s
}

static void test_meadow_night_chills_but_never_freezes() {
    SurvivalState s;
    s.fullness = 100.0f;
    Environment env;
    env.darkness = 1.0f;
    run(s, env, 20 * 60); // a whole 20-minute night outside
    CHECK(s.warmth > 0.0f);
    CHECK(s.warmth < kWarmthMax);
    CHECK(near(s.warmth, 100.0f - 0.06f * 1200.0f, 0.5f));
}

static void test_snow_night_freezes_without_help() {
    SurvivalState s;
    Environment env;
    env.climate = Climate::Snow;
    env.darkness = 1.0f;
    run(s, env, 333);
    CHECK(s.warmth < 1.0f);
    int hp = run(s, env, 60);
    CHECK(hp <= -2); // freezing: -1 / 20 s (minus any fed regen, which stops)
    SurvivalTick t = tickSurvival(s, env, 0.0f);
    CHECK(t.freezing && t.chilled);
    CHECK(near(t.speedMul, kFreezingSpeedMul));
}

static void test_campfire_beats_snow_night() {
    SurvivalState s;
    s.warmth = 40.0f;
    Environment env;
    env.climate = Climate::Snow;
    env.darkness = 1.0f;
    env.nearCampfire = true;
    run(s, env, 10);
    CHECK(near(s.warmth, 40.0f + (2.0f - 0.30f) * 10.0f));
}

static void test_insulation_and_warmed_buff_cut_cold() {
    Environment env;
    env.climate = Climate::Snow;
    env.darkness = 1.0f;
    env.insulation = 0.6f; // the full wool set
    SurvivalState a;
    run(a, env, 100);
    CHECK(near(a.warmth, 100.0f - 0.30f * 0.4f * 100.0f, 0.1f));
    SurvivalState b;
    b.warmedSec = 1000.0f;
    run(b, env, 100);
    CHECK(near(b.warmth, 100.0f - 0.30f * 0.4f * 0.5f * 100.0f, 0.1f));
    // Insulation is capped.
    env.insulation = 5.0f;
    SurvivalState c;
    run(c, env, 100);
    CHECK(near(c.warmth, 100.0f - 0.30f * (1.0f - kInsulationCap) * 100.0f, 0.1f));
    // Chill Ward: nothing gets through.
    SurvivalState d;
    d.chillWardSec = 200.0f;
    run(d, env, 100);
    CHECK(d.warmth == kWarmthMax);
}

static void test_indoors_and_mine_have_no_cold() {
    Environment env;
    env.climate = Climate::Snow;
    env.darkness = 1.0f;
    env.raining = true;
    env.indoors = true;
    CHECK(ambientCold(env, true) == 0.0f);
    env.indoors = false;
    env.inMine = true;
    CHECK(ambientCold(env, true) == 0.0f);
    env.inMine = false;
    CHECK(near(ambientCold(env, false), 0.30f + kSnowfallCold));
    CHECK(near(ambientCold(env, true), 0.30f + kSnowfallCold + kWetCold));
    env.climate = Climate::Meadow;
    CHECK(near(ambientCold(env, false), 0.06f + kRainCold));
}

static void test_swimming_leaves_you_wet() {
    SurvivalState s;
    Environment env;
    env.swimming = true;
    tickSurvival(s, env, 1.0f);
    CHECK(s.wetSec == kWetLingerSec);
    env.swimming = false;
    float before = s.warmth;
    tickSurvival(s, env, 10.0f); // a meadow noon, but wet
    CHECK(s.warmth < before);
    run(s, env, 60);
    CHECK(s.wetSec == 0.0f);
}

static void test_sleep() {
    SurvivalState s;
    s.fullness = 50.0f;
    s.warmth = 10.0f;
    applySleep(s);
    CHECK(near(s.fullness, 30.0f));
    CHECK(s.warmth == kWarmthMax);
}

static void test_eating_and_potions() {
    SurvivalState s;
    s.fullness = 10.0f;
    ConsumeResult r = consume(s, kRpgFishStew, 6);
    CHECK(r.ok);
    CHECK(near(s.fullness, 70.0f));
    CHECK(r.heal == 3);
    CHECK(s.warmedSec == 300.0f);
    // Raw food keeps today's mine heal values.
    r = consume(s, core::kItemHoney, 6);
    CHECK(r.ok && r.heal == 3);
    // Not food.
    r = consume(s, core::kItemWood, 6);
    CHECK(!r.ok);
    CHECK(consumableOf(core::kItemWheat) == nullptr);
    // Potions.
    r = consume(s, kRpgGreaterHealing, 12);
    CHECK(r.heal == 12);
    s.warmth = 5.0f;
    consume(s, kRpgWarmingBrew, 6);
    CHECK(s.warmth == kWarmthMax && s.warmedSec == kWarmingBrewSec);
    r = consume(s, kRpgSapTincture, 6);
    CHECK(r.sapRestore == 25);
    r = consume(s, kRpgPhilosophersSap, 6);
    CHECK(r.maxSapBonus);
    r = consume(s, kRpgStaminaTonic, 6);
    CHECK(r.staminaRefill && s.staminaTonicSec == kStaminaTonicSec);
    consume(s, kRpgNightWard, 6);
    CHECK(s.nightWardSec == kNightWardSec);
    consume(s, kRpgElixirOfReturn, 6);
    CHECK(s.returnCharm);
    // Every dish and potion recipe output is consumable (Fertilizer is not).
    for (int id = kRpgRoastMinnow; id <= kRpgPhilosophersSap; id++) {
        if (id == kRpgGlyphFertilizer) CHECK(consumableOf(static_cast<core::ItemId>(id)) == nullptr);
        else CHECK(consumableOf(static_cast<core::ItemId>(id)) != nullptr);
    }
    // Everything that heals in the mine can be eaten, for the same heal.
    for (int id = 1; id < core::kItemCount; id++) {
        int heal = core::healValueOf(static_cast<core::ItemId>(id));
        if (heal == 0) continue;
        const Consumable* c = consumableOf(static_cast<core::ItemId>(id));
        CHECK(c != nullptr);
        if (c) CHECK(c->heal == heal);
        else printf("    not edible: %s\n", core::kItemTable[id].name);
    }
    // Fullness clamps.
    s.fullness = 90.0f;
    consume(s, kRpgHearthFeast, 6);
    CHECK(s.fullness == kFullnessMax);
}

static void test_knockout_drops_half_of_each_stack() {
    SurvivalState s;
    s.fullness = 5.0f;
    s.warmth = 0.0f;
    ItemBag carried = bagOf({{core::kItemWood, 9}, {core::kItemBerries, 1}, {core::kItemAxe, 1},
                       {kRpgCopperSword, 1}, {kRpgHeartShardFrost, 1}, {kRpgWoolCoat, 1}});
    KnockoutResult r = knockOut(s, 10, carried);
    auto dropped = [&](core::ItemId id) {
        int n = 0;
        for (const core::ItemStack& d : r.dropped)
            if (d.item == id) n += d.count;
        return n;
    };
    CHECK(r.sendHome && !r.revivedInPlace);
    CHECK(r.hpAfter == 5);
    CHECK(countOf(carried, core::kItemWood) == 4);
    CHECK(dropped(core::kItemWood) == 5); // rounded up
    CHECK(countOf(carried, core::kItemBerries) == 0);
    CHECK(dropped(core::kItemBerries) == 1);
    CHECK(dropped(core::kItemAxe) == 0 && dropped(kRpgCopperSword) == 0);
    // Gear and shards stay.
    CHECK(countOf(carried, core::kItemAxe) == 1);
    CHECK(countOf(carried, kRpgCopperSword) == 1);
    CHECK(countOf(carried, kRpgHeartShardFrost) == 1);
    CHECK(countOf(carried, kRpgWoolCoat) == 1);
    CHECK(s.fullness == kKnockoutMinFullness);
    CHECK(s.warmth == kKnockoutMinWarmth);
}

static void test_knockout_protections() {
    SurvivalState s;
    s.returnCharm = true;
    ItemBag carried = bagOf({{core::kItemStone, 10}});
    KnockoutResult r = knockOut(s, 6, carried);
    CHECK(r.sendHome);
    CHECK(countOf(carried, core::kItemStone) == 10 && r.dropped.empty());
    CHECK(!s.returnCharm);

    s.phoenixPct = 75;
    r = knockOut(s, 8, carried);
    CHECK(r.revivedInPlace && !r.sendHome);
    CHECK(r.hpAfter == 6);
    CHECK(s.phoenixPct == 0);
    CHECK(countOf(carried, core::kItemStone) == 10);
}

static void test_max_hp_grows_with_combat() {
    CHECK(maxHpFor(1) == 6);
    CHECK(maxHpFor(14) == 6);
    CHECK(maxHpFor(15) == 8);
    CHECK(maxHpFor(100) == 18);
}

static void test_night_spawn_rules() {
    SurvivalState s;
    NightSpot pine;
    pine.climate = Climate::Pine;
    pine.tilesFromSpawn = 400;
    CHECK(nightSpawnChancePct(s, pine, 0.5f, 0) == 0); // not dark enough
    CHECK(nightSpawnChancePct(s, pine, 1.0f, 0) == 40);
    CHECK(nightSpawnChancePct(s, pine, 1.0f, 4) == 0); // at the cap
    NightSpot p = pine;
    p.tilesToLight = 8; // by a campfire/lamp
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 0);
    p = pine;
    p.tilesToLantern = 14; // a Spirit Lantern reaches further
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 0);
    p.tilesToLantern = 15;
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 40);
    p = pine;
    p.tilesToCamp = 12;
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 0);
    p = pine;
    p.indoors = true; // a lit home is safe
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 0);
    p = pine;
    p.biomeRestored = true; // half the danger
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 20);
    p = pine;
    p.tilesFromSpawn = 5000;
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 60);
    // Outer biomes are dangerous from their first tile...
    p = pine;
    p.tilesFromSpawn = 0;
    CHECK(nightSpawnChancePct(s, p, 1.0f, 0) == 20);
    // ...the heartland is quiet near home.
    NightSpot meadow;
    meadow.tilesFromSpawn = 149;
    CHECK(nightSpawnChancePct(s, meadow, 1.0f, 0) == 0);
    meadow.tilesFromSpawn = 200;
    CHECK(nightSpawnChancePct(s, meadow, 1.0f, 0) == 30);
    s.nightWardSec = 10.0f;
    CHECK(nightSpawnChancePct(s, pine, 1.0f, 0) == 0);
    CHECK(nightFoesFlee(0.2f) && !nightFoesFlee(0.5f));
    CHECK(inSafeLight(8, 9999) && inSafeLight(9999, 14) && !inSafeLight(9, 15));
}

static void test_preserve_and_perks_stretch_buffs() {
    SurvivalState s;
    consume(s, kRpgVeggieSoup, 6);
    CHECK(s.warmedSec == 300.0f);
    s = SurvivalState{};
    castPreserve(s, 200);
    consume(s, kRpgVeggieSoup, 6);
    CHECK(s.warmedSec == 600.0f);
    ConsumeMods mods;
    mods.distilling = true;
    consume(s, kRpgIronskinElixir, 6, mods); // 180 * 1.5 * 2
    CHECK(s.ironskinSec == 540.0f);
    // Preserve's window runs out.
    Environment env;
    tickSurvival(s, env, kPreserveWindowSec);
    s.ironskinSec = 0.0f;
    consume(s, kRpgIronskinElixir, 6);
    CHECK(s.ironskinSec == kIronskinSec);
    // Hearty Meals: dishes only.
    s = SurvivalState{};
    s.fullness = 0.0f;
    mods = ConsumeMods{};
    mods.heartyMeals = true;
    consume(s, kRpgBread, 6, mods);
    CHECK(s.fullness == 50.0f);
    s.fullness = 0.0f;
    consume(s, core::kItemApple, 6, mods);
    CHECK(s.fullness == 12.0f);
}

static void test_milestones_cover_every_skill() {
    int perSkill[kAllSkillCount] = {};
    for (int i = 0; i < kMilestoneCount; i++) {
        const Milestone& m = kMilestones[i];
        CHECK(m.skill < kAllSkillCount);
        CHECK(m.level >= 1 && m.level <= 100);
        CHECK(static_cast<int>(m.unlock) == i); // table in enum order
        perSkill[m.skill]++;
    }
    CHECK(kMilestoneCount == static_cast<int>(Unlock::Count));
    for (int sIdx = 0; sIdx < kAllSkillCount; sIdx++) CHECK(perSkill[sIdx] >= 2);
    int levels[kAllSkillCount] = {};
    for (int& l : levels) l = 1;
    CHECK(!hasUnlock(Unlock::Greenhouse, levels));
    levels[sk(core::Skill::Farming)] = 20;
    CHECK(hasUnlock(Unlock::Greenhouse, levels));
    CHECK(hasUnlock(Unlock::CalmSpirits, levels));
    CHECK(milestone(Unlock::Shearing).level == 30);
    CHECK(milestone(Unlock::Spearfishing).skill == sk(core::Skill::Fishing));
}

static void test_night_foes_by_climate() {
    uint32_t rng = 1;
    CHECK(rollNightFoe(Climate::Snow, rng) == NightFoe::Frostling);
    CHECK(rollNightFoe(Climate::Fall, rng) == NightFoe::Gravewalker);
    CHECK(rollNightFoe(Climate::Pine, rng) == NightFoe::Shade);
    int wisps = 0, shades = 0;
    for (int i = 0; i < 400; i++) {
        NightFoe f = rollNightFoe(Climate::Meadow, rng);
        if (f == NightFoe::Wisp) wisps++;
        if (f == NightFoe::Shade) shades++;
    }
    CHECK(wisps + shades == 400);
    CHECK(shades > 50 && shades < 150);
    CHECK(nightFoeHp(NightFoe::Wisp, 0) == 4);
    CHECK(nightFoeHp(NightFoe::Wisp, 250) == 6);
    CHECK(nightFoeHp(NightFoe::Wisp, 100000) == 10);
    CHECK(nightFoeXp(NightFoe::Gravewalker, 300) == 18 + 6);
    CHECK(nightFoeDef(NightFoe::Frostling).chillOnHit > 0.0f);
}

int main() {
    printf("test_survival:\n");
    RUN(test_rpg_item_table_is_complete);
    RUN(test_fullness_drains_in_forty_minutes);
    RUN(test_sprinting_burns_faster);
    RUN(test_starving_hurts_every_thirty_seconds);
    RUN(test_well_fed_regenerates);
    RUN(test_meadow_day_keeps_you_warm);
    RUN(test_meadow_night_chills_but_never_freezes);
    RUN(test_snow_night_freezes_without_help);
    RUN(test_campfire_beats_snow_night);
    RUN(test_insulation_and_warmed_buff_cut_cold);
    RUN(test_indoors_and_mine_have_no_cold);
    RUN(test_swimming_leaves_you_wet);
    RUN(test_sleep);
    RUN(test_eating_and_potions);
    RUN(test_knockout_drops_half_of_each_stack);
    RUN(test_knockout_protections);
    RUN(test_max_hp_grows_with_combat);
    RUN(test_night_spawn_rules);
    RUN(test_night_foes_by_climate);
    RUN(test_preserve_and_perks_stretch_buffs);
    RUN(test_milestones_cover_every_skill);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
