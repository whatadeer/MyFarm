#include "core/recipes.h"

namespace core {
namespace rpg {

namespace {

constexpr RpgSkill kCook = RpgSkill::Cooking;
constexpr RpgSkill kSmith = RpgSkill::Smithing;
constexpr RpgSkill kAlch = RpgSkill::Alchemy;
constexpr Station kFire = Station::Campfire;
constexpr Station kBench = Station::Workbench;
constexpr Station kForge = Station::Forge;
constexpr Station kPot = Station::Cauldron;

// {out, outCount, station, skill, level, xp, inCount, {ingredients}}
const Recipe kRecipes[] = {
    // --- Cooking (Campfire) ---------------------------------------------------
    {kRpgRoastMinnow, 1, kFire, kCook, 1, 6, 1, {{kItemFishSmall, 1}}},
    {kRpgToastedMushroom, 1, kFire, kCook, 1, 5, 1, {{kItemMushroom, 2}}},
    {kRpgFriedEgg, 1, kFire, kCook, 2, 6, 1, {{kItemEgg, 1}}},
    {kRpgBerryTart, 1, kFire, kCook, 5, 10, 2, {{kItemBerries, 3}, {kItemWheat, 1}}},
    {kRpgBread, 1, kFire, kCook, 6, 10, 1, {{kItemWheat, 3}}},
    {kRpgHoneyTea, 1, kFire, kCook, 8, 8, 2, {{kItemHoney, 1}, {kItemBerries, 1}}},
    {kRpgVeggieSoup, 1, kFire, kCook, 10, 14, 3,
     {{kItemCarrot, 1}, {kItemTurnip, 1}, {kItemRadish, 1}}},
    {kRpgFishStew, 1, kFire, kCook, 15, 20, 3,
     {{kItemFishMed, 1}, {kItemCarrot, 1}, {kItemMilk, 1}}},
    {kRpgPancakes, 1, kFire, kCook, 18, 18, 3,
     {{kItemWheat, 2}, {kItemEgg, 1}, {kItemMilk, 1}}},
    {kRpgGardenSalad, 1, kFire, kCook, 22, 22, 3,
     {{kItemLettuce, 1}, {kItemCucumber, 1}, {kItemTomato, 1}}},
    {kRpgPumpkinSoup, 1, kFire, kCook, 25, 26, 2, {{kItemPumpkin, 1}, {kItemMilk, 1}}},
    {kRpgCauliflowerGratin, 1, kFire, kCook, 28, 24, 3,
     {{kItemCauliflower, 1}, {kItemMilk, 1}, {kItemWheat, 1}}},
    {kRpgFruitBowl, 1, kFire, kCook, 30, 30, 4,
     {{kItemApple, 1}, {kItemOrange, 1}, {kItemPear, 1}, {kItemPeach, 1}}},
    {kRpgSeafoodPlatter, 1, kFire, kCook, 35, 40, 3,
     {{kItemCrab, 1}, {kItemShrimp, 1}, {kItemLobster, 1}}},
    {kRpgStarfruitGlaze, 1, kFire, kCook, 50, 60, 2, {{kItemStarfruit, 1}, {kItemHoney, 1}}},
    {kRpgHearthFeast, 1, kFire, kCook, 65, 90, 4,
     {{kItemCorn, 1}, {kItemBeetroot, 1}, {kItemEggplant, 1}, {kItemFishBig, 1}}},

    // --- Smithing: smelting (Forge) -------------------------------------------
    {kRpgCopperBar, 1, kForge, kSmith, 1, 8, 2, {{kItemOre, 3}, {kItemCoal, 1}}},
    {kRpgGoldBar, 1, kForge, kSmith, 30, 20, 2, {{kRpgGoldOre, 3}, {kItemCoal, 2}}},
    // --- Smithing: weapons ------------------------------------------------------
    {kRpgWoodSword, 1, kBench, kSmith, 1, 5, 1, {{kItemWood, 5}}},
    {kRpgStoneSword, 1, kBench, kSmith, 5, 10, 2, {{kItemWood, 2}, {kItemStone, 6}}},
    {kRpgCopperSword, 1, kForge, kSmith, 15, 30, 2, {{kItemWood, 1}, {kRpgCopperBar, 4}}},
    {kRpgGoldSword, 1, kForge, kSmith, 35, 60, 2, {{kRpgCopperBar, 2}, {kRpgGoldBar, 4}}},
    {kRpgEmeraldBlade, 1, kForge, kSmith, 55, 120, 3,
     {{kRpgGoldBar, 3}, {kItemEmerald, 3}, {kRpgSapFlask, 2}}},
    {kRpgDiamondBlade, 1, kForge, kSmith, 55, 120, 3,
     {{kRpgGoldBar, 3}, {kItemDiamond, 3}, {kRpgSapFlask, 2}}},
    {kRpgRubyBlade, 1, kForge, kSmith, 55, 120, 3,
     {{kRpgGoldBar, 3}, {kItemRuby, 3}, {kRpgSapFlask, 2}}},
    {kRpgAmethystBlade, 1, kForge, kSmith, 55, 120, 3,
     {{kRpgGoldBar, 3}, {kItemAmethyst, 3}, {kRpgSapFlask, 2}}},
    // --- Smithing: armour -------------------------------------------------------
    {kRpgWoolHood, 1, kBench, kSmith, 3, 8, 1, {{kRpgWool, 4}}},
    {kRpgWoolCoat, 1, kBench, kSmith, 5, 14, 1, {{kRpgWool, 8}}},
    {kRpgWoolBoots, 1, kBench, kSmith, 3, 7, 2, {{kRpgWool, 3}, {kItemHay, 1}}},
    {kRpgCopperHelm, 1, kForge, kSmith, 18, 30, 1, {{kRpgCopperBar, 3}}},
    {kRpgCopperMail, 1, kForge, kSmith, 22, 55, 1, {{kRpgCopperBar, 6}}},
    {kRpgCopperBoots, 1, kForge, kSmith, 16, 22, 1, {{kRpgCopperBar, 2}}},
    {kRpgGoldHelm, 1, kForge, kSmith, 38, 70, 2, {{kRpgGoldBar, 3}, {kRpgCopperBar, 1}}},
    {kRpgGoldPlate, 1, kForge, kSmith, 42, 130, 2, {{kRpgGoldBar, 6}, {kRpgCopperBar, 2}}},
    {kRpgGoldBoots, 1, kForge, kSmith, 36, 50, 2, {{kRpgGoldBar, 2}, {kRpgCopperBar, 1}}},
    {kRpgCrystalHelm, 1, kForge, kSmith, 60, 150, 2, {{kRpgGoldBar, 2}, {kItemAmethyst, 2}}},
    {kRpgCrystalPlate, 1, kForge, kSmith, 65, 260, 3,
     {{kRpgGoldBar, 4}, {kItemDiamond, 2}, {kItemRuby, 2}}},
    {kRpgCrystalBoots, 1, kForge, kSmith, 58, 120, 2, {{kRpgGoldBar, 2}, {kItemEmerald, 2}}},

    // --- Alchemy (Cauldron) ---------------------------------------------------
    {kItemPotion, 1, kPot, kAlch, 1, 8, 2, {{kItemBerries, 3}, {kItemMushroom, 1}}},
    {kRpgStaminaTonic, 1, kPot, kAlch, 5, 10, 2, {{kItemHoney, 1}, {kItemCarrot, 2}}},
    {kRpgWarmingBrew, 1, kPot, kAlch, 10, 14, 3,
     {{kItemMushroom, 2}, {kItemHoney, 1}, {kItemCoal, 1}}},
    {kRpgSapTincture, 1, kPot, kAlch, 12, 16, 2, {{kRpgSapFlask, 2}, {kItemBerries, 2}}},
    {kRpgIronskinElixir, 1, kPot, kAlch, 20, 24, 3,
     {{kItemOre, 2}, {kItemMushroom, 1}, {kItemBeetroot, 1}}},
    {kRpgSwiftfootDraught, 1, kPot, kAlch, 25, 28, 3,
     {{kItemSunflower, 1}, {kItemCucumber, 1}, {kItemHoney, 1}}},
    {kRpgNightWard, 1, kPot, kAlch, 30, 32, 3,
     {{kItemEggplant, 1}, {kItemFishMed, 1}, {kItemCoal, 1}}},
    {kRpgGlyphFertilizer, 1, kPot, kAlch, 35, 36, 3,
     {{kRpgSapFlask, 1}, {kItemHoney, 1}, {kItemPumpkin, 1}}},
    {kRpgGreaterHealing, 1, kPot, kAlch, 40, 45, 3,
     {{kItemPotion, 1}, {kItemStarfruit, 1}, {kItemHoney, 1}}},
    {kRpgElixirOfReturn, 1, kPot, kAlch, 55, 70, 3,
     {{kItemPear, 1}, {kItemAmethyst, 1}, {kRpgSapFlask, 1}}},
    {kRpgPhilosophersSap, 1, kPot, kAlch, 75, 200, 5,
     {{kItemRuby, 1}, {kItemDiamond, 1}, {kItemEmerald, 1}, {kItemAmethyst, 1},
      {kRpgSapFlask, 3}}},
};

constexpr int kRecipeCount = static_cast<int>(sizeof(kRecipes) / sizeof(kRecipes[0]));

} // namespace

const Recipe* recipeTable(int* count) {
    if (count) *count = kRecipeCount;
    return kRecipes;
}

const Recipe* recipeFor(ItemId out) {
    for (const Recipe& r : kRecipes)
        if (r.out == out) return &r;
    return nullptr;
}

CraftResult canCraft(const Recipe& r, const ItemBag& bag, int skillLevel) {
    if (skillLevel < r.levelReq) return CraftResult::LevelTooLow;
    for (int i = 0; i < r.inCount; i++)
        if (countOf(bag, r.in[i].item) < r.in[i].count) return CraftResult::MissingIngredients;
    return CraftResult::Ok;
}

CraftOutcome craft(const Recipe& r, ItemBag& bag, int skillLevel, uint32_t& rng) {
    CraftOutcome o;
    o.result = canCraft(r, bag, skillLevel);
    if (o.result != CraftResult::Ok) return o;
    for (int i = 0; i < r.inCount; i++) take(bag, r.in[i].item, r.in[i].count);
    o.made = r.outCount;
    const ItemDef* d = anyItemDef(r.out);
    bool stackable = d && d->maxStack > 1;
    if (stackable && static_cast<int>(rpgRand(rng) % 100) < craftDoubleChancePct(skillLevel))
        o.made *= 2;
    give(bag, r.out, o.made);
    o.xp = r.xp;
    return o;
}

} // namespace rpg
} // namespace core
