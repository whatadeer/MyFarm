// Host-native tests for core/recipes: the Cooking/Smithing/Alchemy table
// and the craft transaction (rpg.md phase 5).
#include "core/recipes.h"

#include "core/gear.h"
#include "core/survival.h"
#include "minitest.h"

using namespace core::rpg;

static void test_table_is_sane() {
    int n = 0;
    const Recipe* t = recipeTable(&n);
    CHECK(n == 16 + 22 + 11);
    for (int i = 0; i < n; i++) {
        const Recipe& r = t[i];
        CHECK(r.outCount >= 1);
        CHECK(r.inCount >= 1 && r.inCount <= kMaxIngredients);
        CHECK(r.levelReq >= 1 && r.levelReq <= 100);
        CHECK(r.xp > 0);
        CHECK(anyItemDef(r.out) != nullptr);
        for (int k = 0; k < r.inCount; k++) {
            CHECK(r.in[k].count > 0);
            CHECK(anyItemDef(r.in[k].item) != nullptr);
        }
        // Each output is made exactly one way.
        CHECK(recipeFor(r.out) == &r);
        // Station matches skill.
        if (r.skill == RpgSkill::Cooking) CHECK(r.station == Station::Campfire);
        if (r.skill == RpgSkill::Alchemy) CHECK(r.station == Station::Cauldron);
        if (r.skill == RpgSkill::Smithing)
            CHECK(r.station == Station::Forge || r.station == Station::Workbench);
    }
}

static void test_every_dish_and_gear_has_a_recipe() {
    for (int id = kRpgWoodSword; id <= kRpgPhilosophersSap; id++)
        CHECK(recipeFor(static_cast<core::ItemId>(id)) != nullptr);
    CHECK(recipeFor(kRpgCopperBar) != nullptr);
    CHECK(recipeFor(kRpgGoldBar) != nullptr);
    CHECK(recipeFor(core::kItemPotion) != nullptr);
    // Every crafted weapon is a weapon, every crafted armour piece is armour.
    for (int id = kRpgWoodSword; id <= kRpgAmethystBlade; id++)
        CHECK(isWeapon(static_cast<core::ItemId>(id)));
    for (int id = kRpgWoolHood; id <= kRpgCrystalBoots; id++)
        CHECK(armourDef(static_cast<core::ItemId>(id)) != nullptr);
    // Every cooked dish is food.
    int n = 0;
    const Recipe* t = recipeTable(&n);
    for (int i = 0; i < n; i++)
        if (t[i].skill == RpgSkill::Cooking) CHECK(consumableOf(t[i].out) != nullptr);
}

static void test_craft_spends_and_gives() {
    ItemBag bag = {{core::kItemOre, 7}, {core::kItemCoal, 2}};
    uint32_t rng = 7;
    const Recipe* bar = recipeFor(kRpgCopperBar);
    CraftOutcome o = craft(*bar, bag, 1, rng); // level 1: 0% double
    CHECK(o.result == CraftResult::Ok);
    CHECK(o.made == 1 && o.xp == 8);
    CHECK(countOf(bag, core::kItemOre) == 4);
    CHECK(countOf(bag, core::kItemCoal) == 1);
    CHECK(countOf(bag, kRpgCopperBar) == 1);
    craft(*bar, bag, 1, rng);
    CHECK(countOf(bag, kRpgCopperBar) == 2);
    CHECK(countOf(bag, core::kItemCoal) == 0);
    o = craft(*bar, bag, 1, rng);
    CHECK(o.result == CraftResult::MissingIngredients && o.made == 0 && o.xp == 0);
    CHECK(countOf(bag, core::kItemOre) == 1); // nothing spent on failure
}

static void test_level_gate() {
    ItemBag bag = {{kRpgGoldOre, 3}, {core::kItemCoal, 2}};
    uint32_t rng = 1;
    CraftOutcome o = craft(*recipeFor(kRpgGoldBar), bag, 29, rng);
    CHECK(o.result == CraftResult::LevelTooLow);
    CHECK(countOf(bag, kRpgGoldOre) == 3);
    CHECK(canCraft(*recipeFor(kRpgGoldBar), bag, 30) == CraftResult::Ok);
}

static void test_doubles_only_for_stackables() {
    CHECK(craftDoubleChancePct(1) == 0);
    CHECK(craftDoubleChancePct(40) == 10);
    CHECK(craftDoubleChancePct(100) == 25);
    // At level 100, ~25% of bread comes out double.
    ItemBag bag = {{core::kItemWheat, 3000}};
    uint32_t rng = 99;
    int doubles = 0;
    for (int i = 0; i < 1000; i++)
        if (craft(*recipeFor(kRpgBread), bag, 100, rng).made == 2) doubles++;
    CHECK(doubles > 180 && doubles < 320);
    // Swords never double.
    ItemBag wood = {{core::kItemWood, 500}};
    for (int i = 0; i < 100; i++) CHECK(craft(*recipeFor(kRpgWoodSword), wood, 100, rng).made == 1);
}

static void test_five_ingredient_recipe() {
    const Recipe* r = recipeFor(kRpgPhilosophersSap);
    CHECK(r->inCount == 5);
    ItemBag bag = {{core::kItemRuby, 1}, {core::kItemDiamond, 1}, {core::kItemEmerald, 1},
                   {core::kItemAmethyst, 1}, {kRpgSapFlask, 2}};
    CHECK(canCraft(*r, bag, 75) == CraftResult::MissingIngredients);
    give(bag, kRpgSapFlask, 1);
    uint32_t rng = 3;
    CHECK(craft(*r, bag, 75, rng).result == CraftResult::Ok);
    CHECK(countOf(bag, kRpgSapFlask) == 0);
    CHECK(countOf(bag, kRpgPhilosophersSap) >= 1);
}

int main() {
    printf("test_recipes:\n");
    RUN(test_table_is_sane);
    RUN(test_every_dish_and_gear_has_a_recipe);
    RUN(test_craft_spends_and_gives);
    RUN(test_level_gate);
    RUN(test_doubles_only_for_stackables);
    RUN(test_five_ingredient_recipe);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
