// Host-native tests for core/recipes: the Cooking/Smithing/Alchemy table
// (plus Herding's warm clothes and Logging's charcoal), teaching gates,
// Ember's Stoke, and the craft transaction (rpg.md phase 5).
#include "core/recipes.h"

#include "core/gear.h"
#include "core/survival.h"
#include "minitest.h"
#include "bag_helper.h"

using namespace core::rpg;

constexpr RecipeMask kAll = ~0ull;

static void test_table_is_sane() {
    int n = 0;
    const Recipe* t = recipeTable(&n);
    CHECK(n == 18 + 23 + 11);
    for (int i = 0; i < n; i++) {
        const Recipe& r = t[i];
        CHECK(recipeIndex(r) == i);
        CHECK(r.outCount >= 1);
        CHECK(r.inCount >= 1 && r.inCount <= kMaxIngredients);
        CHECK(r.levelReq >= 1 && r.levelReq <= 100);
        CHECK(r.xp > 0);
        CHECK(r.skill < kAllSkillCount);
        CHECK(anyItemDef(r.out) != nullptr);
        for (int k = 0; k < r.inCount; k++) {
            CHECK(r.in[k].count > 0);
            CHECK(anyItemDef(r.in[k].item) != nullptr);
        }
        CHECK(recipeFor(r.out) == &r); // each output is made exactly one way
        if (r.skill == sk(RpgSkill::Cooking)) CHECK(r.station == Station::Campfire);
        if (r.skill == sk(RpgSkill::Alchemy)) CHECK(r.station == Station::Cauldron);
        if (r.skill == sk(RpgSkill::Smithing))
            CHECK(r.station == Station::Forge || r.station == Station::Workbench);
    }
}

static void test_every_dish_and_gear_has_a_recipe() {
    for (int id = kRpgWoodSword; id <= kRpgPhilosophersSap; id++)
        CHECK(recipeFor(static_cast<core::ItemId>(id)) != nullptr);
    CHECK(recipeFor(kRpgCopperBar) != nullptr);
    CHECK(recipeFor(kRpgGoldBar) != nullptr);
    CHECK(recipeFor(core::kItemPotion) != nullptr);
    for (int id = kRpgWoodSword; id <= kRpgAmethystBlade; id++)
        CHECK(isWeapon(static_cast<core::ItemId>(id)));
    for (int id = kRpgWoolHood; id <= kRpgCrystalBoots; id++)
        CHECK(armourDef(static_cast<core::ItemId>(id)) != nullptr);
    int n = 0;
    const Recipe* t = recipeTable(&n);
    for (int i = 0; i < n; i++)
        if (t[i].skill == sk(RpgSkill::Cooking)) CHECK(consumableOf(t[i].out) != nullptr);
}

static void test_old_skills_own_their_recipes() {
    // Herding 30 sews warm clothes; Logging 30 burns charcoal.
    const Recipe* coat = recipeFor(kRpgWoolCoat);
    CHECK(coat->skill == sk(core::Skill::Herding));
    CHECK(coat->levelReq >= milestone(Unlock::WarmClothes).level);
    const Recipe* coal = recipeFor(core::kItemCoal);
    CHECK(coal->skill == sk(core::Skill::Logging));
    CHECK(coal->levelReq == milestone(Unlock::Charcoal).level);
    // Mycology's reagents feed Alchemy.
    CHECK(recipeFor(kRpgNightWard)->in[0].item == kRpgGlowcap);
    CHECK(recipeFor(kRpgElixirOfReturn)->in[1].item == kRpgSkullcap);
    CHECK(recipeFor(kRpgIronskinElixir)->in[1].item == kRpgTruffle);
}

static void test_craft_spends_and_gives() {
    ItemBag bag = bagOf({{core::kItemOre, 7}, {core::kItemCoal, 2}});
    uint32_t rng = 7;
    const Recipe* bar = recipeFor(kRpgCopperBar);
    CraftOutcome o = craft(*bar, bag, 1, 0, rng); // level 1: 0% double
    CHECK(o.result == CraftResult::Ok);
    CHECK(o.made == 1 && o.xp == 8 && !o.stoked);
    CHECK(countOf(bag, core::kItemOre) == 4);
    CHECK(countOf(bag, core::kItemCoal) == 1);
    CHECK(countOf(bag, kRpgCopperBar) == 1);
    craft(*bar, bag, 1, 0, rng);
    CHECK(countOf(bag, kRpgCopperBar) == 2);
    CHECK(countOf(bag, core::kItemCoal) == 0);
    o = craft(*bar, bag, 1, 0, rng);
    CHECK(o.result == CraftResult::MissingIngredients && o.made == 0 && o.xp == 0);
    CHECK(countOf(bag, core::kItemOre) == 1); // nothing spent on failure
}

static void test_level_gate() {
    ItemBag bag = bagOf({{kRpgGoldOre, 3}, {core::kItemCoal, 2}});
    uint32_t rng = 1;
    CraftOutcome o = craft(*recipeFor(kRpgGoldBar), bag, 29, 0, rng);
    CHECK(o.result == CraftResult::LevelTooLow);
    CHECK(countOf(bag, kRpgGoldOre) == 3);
    CHECK(canCraft(*recipeFor(kRpgGoldBar), bag, 30, 0) == CraftResult::Ok);
}

static void test_taught_recipes_need_a_teacher() {
    const Recipe* stew = recipeFor(kRpgFishStew);
    const Recipe* soup = recipeFor(kRpgVeggieSoup);
    CHECK(stew->taught && !soup->taught);
    ItemBag bag = bagOf({{core::kItemFishMed, 1}, {core::kItemCarrot, 1}, {core::kItemMilk, 1}});
    CHECK(canCraft(*stew, bag, 99, 0) == CraftResult::NotKnown);
    RecipeMask m = teach(0, *stew);
    CHECK(recipeKnown(*stew, m));
    CHECK(recipeKnown(*soup, 0));
    CHECK(canCraft(*stew, bag, 99, m) == CraftResult::Ok);
}

static void test_stoke_replaces_coal() {
    ItemBag bag = bagOf({{core::kItemOre, 6}});
    uint32_t rng = 1;
    int charges = 0;
    const Recipe* bar = recipeFor(kRpgCopperBar);
    CHECK(craft(*bar, bag, 1, 0, rng, &charges).result == CraftResult::MissingIngredients);
    charges = 2;
    CraftOutcome o = craft(*bar, bag, 1, 0, rng, &charges);
    CHECK(o.result == CraftResult::Ok && o.stoked);
    CHECK(charges == 1);
    CHECK(countOf(bag, kRpgCopperBar) == 1);
    // A coal-free Forge recipe doesn't use a charge.
    ItemBag b2 = bagOf({{core::kItemWood, 1}, {kRpgCopperBar, 4}});
    o = craft(*recipeFor(kRpgCopperSword), b2, 99, 0, rng, &charges);
    CHECK(o.result == CraftResult::Ok && !o.stoked && charges == 1);
    // Stoke doesn't reach the Cauldron.
    ItemBag b3 = bagOf({{core::kItemMushroom, 2}, {core::kItemHoney, 1}});
    CHECK(canCraft(*recipeFor(kRpgWarmingBrew), b3, 99, 0, 5) == CraftResult::MissingIngredients);
}

static void test_doubles_only_for_stackables() {
    CHECK(craftDoubleChancePct(1) == 0);
    CHECK(craftDoubleChancePct(40) == 10);
    CHECK(craftDoubleChancePct(100) == 25);
    ItemBag bag = bagOf({{core::kItemWheat, 3000}});
    uint32_t rng = 99;
    int doubles = 0;
    for (int i = 0; i < 1000; i++)
        if (craft(*recipeFor(kRpgBread), bag, 100, 0, rng).made == 2) doubles++;
    CHECK(doubles > 180 && doubles < 320);
    ItemBag wood = bagOf({{core::kItemWood, 500}});
    for (int i = 0; i < 100; i++)
        CHECK(craft(*recipeFor(kRpgWoodSword), wood, 100, 0, rng).made == 1);
}

static void test_five_ingredient_recipe() {
    const Recipe* r = recipeFor(kRpgPhilosophersSap);
    CHECK(r->inCount == 5);
    ItemBag bag = bagOf({{core::kItemRuby, 1}, {core::kItemDiamond, 1}, {core::kItemEmerald, 1},
                   {core::kItemAmethyst, 1}, {kRpgSkullcap, 1}});
    CHECK(canCraft(*r, bag, 75, kAll) == CraftResult::MissingIngredients);
    give(bag, kRpgSkullcap, 1);
    uint32_t rng = 3;
    CHECK(craft(*r, bag, 75, kAll, rng).result == CraftResult::Ok);
    CHECK(countOf(bag, kRpgSkullcap) == 0);
    CHECK(countOf(bag, kRpgPhilosophersSap) >= 1);
}

int main() {
    printf("test_recipes:\n");
    RUN(test_table_is_sane);
    RUN(test_every_dish_and_gear_has_a_recipe);
    RUN(test_old_skills_own_their_recipes);
    RUN(test_craft_spends_and_gives);
    RUN(test_level_gate);
    RUN(test_taught_recipes_need_a_teacher);
    RUN(test_stoke_replaces_coal);
    RUN(test_doubles_only_for_stackables);
    RUN(test_five_ingredient_recipe);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
