#include "core/recipes.h"

namespace core {
namespace rpg {

namespace {

constexpr SkillIdx kCook = sk(RpgSkill::Cooking);
constexpr SkillIdx kSmith = sk(RpgSkill::Smithing);
constexpr SkillIdx kAlch = sk(RpgSkill::Alchemy);
constexpr SkillIdx kHerd = sk(Skill::Herding);
constexpr SkillIdx kLog = sk(Skill::Logging);
constexpr Station kFire = Station::Campfire;
constexpr Station kBench = Station::Workbench;
constexpr Station kForge = Station::Forge;
constexpr Station kPot = Station::Cauldron;
constexpr bool T = true;  // taught by a spirit villager
constexpr bool K = false; // known from the start

// {out, outCount, station, skill, level, xp, taught, inCount, {ingredients}}
const Recipe kRecipes[] = {
    // --- Cooking (Campfire) ---------------------------------------------------
    {kRpgRoastMinnow, 1, kFire, kCook, 1, 6, K, 1, {{kItemFishSmall, 1}}},
    {kRpgToastedMushroom, 1, kFire, kCook, 1, 5, K, 1, {{kItemMushroom, 2}}},
    {kRpgFriedEgg, 1, kFire, kCook, 2, 6, K, 1, {{kItemEgg, 1}}},
    {kRpgBerryTart, 1, kFire, kCook, 5, 10, K, 2, {{kItemBerries, 3}, {kItemWheat, 1}}},
    {kRpgBread, 1, kFire, kCook, 6, 10, K, 1, {{kItemWheat, 3}}},
    {kRpgHoneyTea, 1, kFire, kCook, 8, 8, K, 2, {{kItemHoney, 1}, {kItemBerries, 1}}},
    {kRpgVeggieSoup, 1, kFire, kCook, 10, 14, K, 3,
     {{kItemCarrot, 1}, {kItemTurnip, 1}, {kItemRadish, 1}}},
    {kRpgFishStew, 1, kFire, kCook, 15, 20, T, 3,
     {{kItemFishMed, 1}, {kItemCarrot, 1}, {kItemMilk, 1}}},
    {kRpgPancakes, 1, kFire, kCook, 18, 18, T, 3,
     {{kItemWheat, 2}, {kItemEgg, 1}, {kItemMilk, 1}}},
    {kRpgTruffleOmelette, 1, kFire, kCook, 20, 22, T, 3,
     {{kItemEgg, 2}, {kRpgTruffle, 1}, {kItemMilk, 1}}},
    {kRpgGardenSalad, 1, kFire, kCook, 22, 22, T, 3,
     {{kItemLettuce, 1}, {kItemCucumber, 1}, {kItemTomato, 1}}},
    {kRpgPumpkinSoup, 1, kFire, kCook, 25, 26, T, 2, {{kItemPumpkin, 1}, {kItemMilk, 1}}},
    {kRpgCauliflowerGratin, 1, kFire, kCook, 28, 24, T, 3,
     {{kItemCauliflower, 1}, {kItemMilk, 1}, {kItemWheat, 1}}},
    {kRpgFruitBowl, 1, kFire, kCook, 30, 30, T, 4,
     {{kItemApple, 1}, {kItemOrange, 1}, {kItemPear, 1}, {kItemPeach, 1}}},
    {kRpgSeaChowder, 1, kFire, kCook, 32, 34, T, 4,
     {{kItemOctopus, 1}, {kItemSnail, 1}, {kItemClownfish, 1}, {kItemMilk, 1}}},
    {kRpgSeafoodPlatter, 1, kFire, kCook, 35, 40, T, 3,
     {{kItemCrab, 1}, {kItemShrimp, 1}, {kItemLobster, 1}}},
    {kRpgStarfruitGlaze, 1, kFire, kCook, 50, 60, T, 2, {{kItemStarfruit, 1}, {kItemHoney, 1}}},
    {kRpgHearthFeast, 1, kFire, kCook, 65, 90, T, 4,
     {{kItemCorn, 1}, {kItemBeetroot, 1}, {kItemEggplant, 1}, {kItemFishBig, 1}}},

    // --- Smithing: smelting (Forge) -------------------------------------------
    {kRpgCopperBar, 1, kForge, kSmith, 1, 8, K, 2, {{kItemOre, 3}, {kItemCoal, 1}}},
    {kRpgGoldBar, 1, kForge, kSmith, 30, 20, K, 2, {{kRpgGoldOre, 3}, {kItemCoal, 2}}},
    // Logging 30 "Charcoal": the renewable Coal source.
    {kItemCoal, 1, kForge, kLog, 30, 6, K, 1, {{kItemWood, 4}}},
    // --- Smithing: weapons ------------------------------------------------------
    {kRpgWoodSword, 1, kBench, kSmith, 1, 5, K, 1, {{kItemWood, 5}}},
    {kRpgStoneSword, 1, kBench, kSmith, 5, 10, K, 2, {{kItemWood, 2}, {kItemStone, 6}}},
    {kRpgCopperSword, 1, kForge, kSmith, 15, 30, K, 2, {{kItemWood, 1}, {kRpgCopperBar, 4}}},
    {kRpgGoldSword, 1, kForge, kSmith, 35, 60, K, 2, {{kRpgCopperBar, 2}, {kRpgGoldBar, 4}}},
    {kRpgEmeraldBlade, 1, kForge, kSmith, 55, 120, T, 3,
     {{kRpgGoldBar, 3}, {kItemEmerald, 3}, {kRpgSapFlask, 2}}},
    {kRpgDiamondBlade, 1, kForge, kSmith, 55, 120, T, 3,
     {{kRpgGoldBar, 3}, {kItemDiamond, 3}, {kRpgSapFlask, 2}}},
    {kRpgRubyBlade, 1, kForge, kSmith, 55, 120, T, 3,
     {{kRpgGoldBar, 3}, {kItemRuby, 3}, {kRpgSapFlask, 2}}},
    {kRpgAmethystBlade, 1, kForge, kSmith, 55, 120, T, 3,
     {{kRpgGoldBar, 3}, {kItemAmethyst, 3}, {kRpgSapFlask, 2}}},
    // --- Warm clothes: Herding 30 (Shearing + Warm Clothes), Workbench ----------
    {kRpgWoolHood, 1, kBench, kHerd, 30, 8, K, 1, {{kRpgWool, 4}}},
    {kRpgWoolCoat, 1, kBench, kHerd, 33, 14, K, 1, {{kRpgWool, 8}}},
    {kRpgWoolBoots, 1, kBench, kHerd, 31, 7, K, 2, {{kRpgWool, 3}, {kItemHay, 1}}},
    // --- Smithing: armour -------------------------------------------------------
    {kRpgCopperHelm, 1, kForge, kSmith, 18, 30, K, 1, {{kRpgCopperBar, 3}}},
    {kRpgCopperMail, 1, kForge, kSmith, 22, 55, K, 1, {{kRpgCopperBar, 6}}},
    {kRpgCopperBoots, 1, kForge, kSmith, 16, 22, K, 1, {{kRpgCopperBar, 2}}},
    {kRpgGoldHelm, 1, kForge, kSmith, 38, 70, K, 2, {{kRpgGoldBar, 3}, {kRpgCopperBar, 1}}},
    {kRpgGoldPlate, 1, kForge, kSmith, 42, 130, K, 2, {{kRpgGoldBar, 6}, {kRpgCopperBar, 2}}},
    {kRpgGoldBoots, 1, kForge, kSmith, 36, 50, K, 2, {{kRpgGoldBar, 2}, {kRpgCopperBar, 1}}},
    {kRpgCrystalHelm, 1, kForge, kSmith, 60, 150, T, 2, {{kRpgGoldBar, 2}, {kItemAmethyst, 2}}},
    {kRpgCrystalPlate, 1, kForge, kSmith, 65, 260, T, 3,
     {{kRpgGoldBar, 4}, {kItemDiamond, 2}, {kItemRuby, 2}}},
    {kRpgCrystalBoots, 1, kForge, kSmith, 58, 120, T, 2, {{kRpgGoldBar, 2}, {kItemEmerald, 2}}},

    // --- Alchemy (Cauldron): Mycology's mushrooms are the reagents -------------
    {kItemPotion, 1, kPot, kAlch, 1, 8, K, 2, {{kItemBerries, 3}, {kItemMushroom, 1}}},
    {kRpgStaminaTonic, 1, kPot, kAlch, 5, 10, K, 2, {{kItemHoney, 1}, {kItemCarrot, 2}}},
    {kRpgWarmingBrew, 1, kPot, kAlch, 10, 14, K, 3,
     {{kItemMushroom, 2}, {kItemHoney, 1}, {kItemCoal, 1}}},
    {kRpgSapTincture, 1, kPot, kAlch, 12, 16, K, 2, {{kRpgSapFlask, 2}, {kItemBerries, 2}}},
    {kRpgIronskinElixir, 1, kPot, kAlch, 20, 24, T, 3,
     {{kItemOre, 2}, {kRpgTruffle, 1}, {kItemBeetroot, 1}}},
    {kRpgSwiftfootDraught, 1, kPot, kAlch, 25, 28, T, 3,
     {{kItemSunflower, 1}, {kItemCucumber, 1}, {kItemHoney, 1}}},
    {kRpgNightWard, 1, kPot, kAlch, 30, 32, T, 3,
     {{kRpgGlowcap, 2}, {kItemEggplant, 1}, {kItemCoal, 1}}},
    {kRpgGlyphFertilizer, 1, kPot, kAlch, 35, 36, T, 3,
     {{kRpgSapFlask, 1}, {kItemHay, 2}, {kItemPumpkin, 1}}},
    {kRpgGreaterHealing, 1, kPot, kAlch, 40, 45, T, 3,
     {{kItemPotion, 1}, {kItemStarfruit, 1}, {kRpgGlowcap, 1}}},
    {kRpgElixirOfReturn, 1, kPot, kAlch, 55, 70, T, 3,
     {{kItemPear, 1}, {kRpgSkullcap, 1}, {kRpgSapFlask, 1}}},
    {kRpgPhilosophersSap, 1, kPot, kAlch, 75, 200, T, 5,
     {{kItemRuby, 1}, {kItemDiamond, 1}, {kItemEmerald, 1}, {kItemAmethyst, 1},
      {kRpgSkullcap, 2}}},
};

constexpr int kRecipeCount = static_cast<int>(sizeof(kRecipes) / sizeof(kRecipes[0]));
static_assert(kRecipeCount <= 64, "RecipeMask is 64 bits");

bool needsCoal(const Recipe& r, int stokeCharges) {
    return !(r.station == Station::Forge && stokeCharges > 0);
}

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

int recipeIndex(const Recipe& r) { return static_cast<int>(&r - kRecipes); }

bool recipeKnown(const Recipe& r, RecipeMask taught) {
    return !r.taught || ((taught >> recipeIndex(r)) & 1);
}

CraftResult canCraft(const Recipe& r, const ItemBag& bag, int skillLevel, RecipeMask taught,
                     int stokeCharges) {
    if (!recipeKnown(r, taught)) return CraftResult::NotKnown;
    if (skillLevel < r.levelReq) return CraftResult::LevelTooLow;
    bool coal = needsCoal(r, stokeCharges);
    for (int i = 0; i < r.inCount; i++) {
        if (r.in[i].item == kItemCoal && !coal) continue;
        if (countOf(bag, r.in[i].item) < r.in[i].count) return CraftResult::MissingIngredients;
    }
    return CraftResult::Ok;
}

CraftOutcome craft(const Recipe& r, ItemBag& bag, int skillLevel, RecipeMask taught,
                   uint32_t& rng, int* stokeCharges) {
    CraftOutcome o;
    int charges = stokeCharges ? *stokeCharges : 0;
    o.result = canCraft(r, bag, skillLevel, taught, charges);
    if (o.result != CraftResult::Ok) return o;
    bool coal = needsCoal(r, charges);
    bool usesCoal = false;
    for (int i = 0; i < r.inCount; i++) {
        if (r.in[i].item == kItemCoal) {
            usesCoal = true;
            if (!coal) continue;
        }
        take(bag, r.in[i].item, r.in[i].count);
    }
    if (usesCoal && !coal) {
        (*stokeCharges)--;
        o.stoked = true;
    }
    o.made = r.outCount;
    const ItemDef* d = anyItemDef(r.out);
    bool stackable = d && d->maxStack > 1;
    if (stackable && static_cast<int>(rpgRand(rng) % 100) < craftDoubleChancePct(skillLevel))
        o.made *= 2;
    o.overflow = give(bag, r.out, o.made);
    o.xp = r.xp;
    return o;
}

} // namespace rpg
} // namespace core
