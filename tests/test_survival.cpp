// Host-native tests for core/survival: hunger, warmth, buffs, the soft
// knockout, and night-threat spawning (rpg.md phase 3).
#include "core/survival.h"

#include <cmath>

#include "minitest.h"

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
    for (int i = 0; i < kRpgItemCount; i++) CHECK(kRpgItemDefs[i].name != nullptr);
    CHECK_STREQ(kRpgItemDefs[kRpgCopperBar - kRpgItemBase].name, "Copper Bar");
    CHECK_STREQ(kRpgItemDefs[kRpgSapTap - kRpgItemBase].name, "Sap Tap");
    CHECK_STREQ(anyItemDef(glyphSeedFor(kSpellWither))->name, "Wither Glyph");
    CHECK_STREQ(anyItemDef(glyphSeedFor(kSpellQuicken))->name, "Quicken Glyph");
    CHECK(anyItemDef(core::kItemWood) != nullptr);
    CHECK(anyItemDef(core::kItemNone) == nullptr);
    // The RPG range sits clear of every real ItemId.
    CHECK(static_cast<int>(kRpgItemBase) > static_cast<int>(core::kItemCount));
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
    // Fullness clamps.
    s.fullness = 90.0f;
    consume(s, kRpgHearthFeast, 6);
    CHECK(s.fullness == kFullnessMax);
}

static void test_knockout_drops_half_of_each_stack() {
    SurvivalState s;
    s.fullness = 5.0f;
    s.warmth = 0.0f;
    ItemBag carried = {{core::kItemWood, 9}, {core::kItemBerries, 1}, {core::kItemAxe, 1},
                       {kRpgCopperSword, 1}, {kRpgHeartShardFrost, 1}, {kRpgWoolCoat, 1}};
    ItemBag satchel;
    KnockoutResult r = knockOut(s, 10, carried, &satchel);
    CHECK(r.sendHome && !r.revivedInPlace);
    CHECK(r.hpAfter == 5);
    CHECK(countOf(carried, core::kItemWood) == 4);
    CHECK(countOf(satchel, core::kItemWood) == 5); // rounded up
    CHECK(countOf(carried, core::kItemBerries) == 0);
    CHECK(countOf(satchel, core::kItemBerries) == 1);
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
    ItemBag carried = {{core::kItemStone, 10}};
    ItemBag satchel;
    KnockoutResult r = knockOut(s, 6, carried, &satchel);
    CHECK(r.sendHome);
    CHECK(countOf(carried, core::kItemStone) == 10 && satchel.empty());
    CHECK(!s.returnCharm);

    s.phoenixPct = 75;
    r = knockOut(s, 8, carried, &satchel);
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
    CHECK(nightSpawnChancePct(s, 0.5f, 400, 100, 100, 0) == 0); // not dark enough
    CHECK(nightSpawnChancePct(s, 1.0f, 400, 8, 100, 0) == 0);   // by a lamp
    CHECK(nightSpawnChancePct(s, 1.0f, 400, 100, 12, 0) == 0);  // at camp
    CHECK(nightSpawnChancePct(s, 1.0f, 400, 100, 100, 4) == 0); // at the cap
    CHECK(nightSpawnChancePct(s, 1.0f, 0, 100, 100, 0) == 20);
    CHECK(nightSpawnChancePct(s, 1.0f, 400, 100, 100, 0) == 40);
    CHECK(nightSpawnChancePct(s, 1.0f, 5000, 100, 100, 0) == 60);
    s.nightWardSec = 10.0f;
    CHECK(nightSpawnChancePct(s, 1.0f, 400, 100, 100, 0) == 0);
    CHECK(nightFoesFlee(0.2f) && !nightFoesFlee(0.5f));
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
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
