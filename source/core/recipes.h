#pragma once

#include <cstdint>

#include "core/rpg_balance.h"

// Phase 5 crafting: every Cooking, Smithing and Alchemy recipe, which
// station makes it, the skill level it needs, and the XP it pays.
// Crafting is instant, like the Workbench today.

namespace core {
namespace rpg {

enum class Station : uint8_t {
    Workbench = 0, // existing
    Campfire = 1,  // existing - cooking happens over the fire
    Forge = 2,     // new (kCostForge)
    Cauldron = 3,  // new (kCostCauldron)
};

struct Ingredient {
    ItemId item;
    uint8_t count;
};

constexpr int kMaxIngredients = 5;

struct Recipe {
    ItemId out;
    uint8_t outCount;
    Station station;
    RpgSkill skill;
    uint8_t levelReq;
    uint16_t xp;
    uint8_t inCount;
    Ingredient in[kMaxIngredients];
};

// The whole table, grouped Cooking, Smithing, Alchemy.
const Recipe* recipeTable(int* count);
// The recipe that makes `out`, or nullptr.
const Recipe* recipeFor(ItemId out);

enum class CraftResult : uint8_t { Ok, LevelTooLow, MissingIngredients };

CraftResult canCraft(const Recipe& r, const ItemBag& bag, int skillLevel);

struct CraftOutcome {
    CraftResult result = CraftResult::MissingIngredients;
    int made = 0;  // items given (outCount, or 2x on a lucky double)
    int xp = 0;    // XP to award in r.skill
};

// Spends the ingredients and gives the output. Stackable outputs (dishes,
// bars, potions) roll craftDoubleChancePct(skillLevel) for a free second
// batch; gear never doubles.
CraftOutcome craft(const Recipe& r, ItemBag& bag, int skillLevel, uint32_t& rng);

} // namespace rpg
} // namespace core
