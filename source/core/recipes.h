#pragma once

#include <cstdint>

#include "core/rpg_balance.h"

// Phase 5 crafting: every Cooking, Smithing and Alchemy recipe (plus the
// two that belong to older skills: Herding's warm clothes and Logging's
// charcoal), which station makes it, the level it needs, the XP it pays,
// and whether a spirit villager has to TEACH it first (spirits.h).
// Crafting is instant, like the Workbench today.

namespace core {
namespace rpg {

enum class Station : uint8_t {
    Workbench = 0, // existing
    Campfire = 1,  // existing - cooking happens over the fire
    Forge = 2,     // new (Mining 10)
    Cauldron = 3,  // new (Mycology 10)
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
    SkillIdx skill;   // gates the recipe and receives its XP
    uint8_t levelReq;
    uint16_t xp;
    bool taught;      // must be learned from a spirit villager first
    uint8_t inCount;
    Ingredient in[kMaxIngredients];
};

// The whole table, grouped Cooking, Smithing (+ Herding/Logging), Alchemy.
const Recipe* recipeTable(int* count);
// The recipe that makes `out`, or nullptr.
const Recipe* recipeFor(ItemId out);
int recipeIndex(const Recipe& r);

// Which taught recipes the player knows: bit recipeIndex(r). Untaught
// recipes are always known.
using RecipeMask = uint64_t;
bool recipeKnown(const Recipe& r, RecipeMask taught);
inline RecipeMask teach(RecipeMask m, const Recipe& r) { return m | (1ull << recipeIndex(r)); }

enum class CraftResult : uint8_t { Ok, NotKnown, LevelTooLow, MissingIngredients };

// `stokeCharges` (nullable): Ember's Stoke - while > 0, a Forge recipe's
// Coal is not needed (and not spent), and one charge is used.
CraftResult canCraft(const Recipe& r, const ItemBag& bag, int skillLevel, RecipeMask taught,
                     int stokeCharges = 0);

struct CraftOutcome {
    CraftResult result = CraftResult::MissingIngredients;
    int made = 0;     // items given (outCount, or 2x on a lucky double)
    int xp = 0;       // XP to award in r.skill
    bool stoked = false; // a Stoke charge replaced the Coal
    int overflow = 0;    // made, but no room in the bag: drop them nearby
};

// Spends the ingredients and gives the output. Stackable outputs (dishes,
// bars, potions) roll craftDoubleChancePct(skillLevel) for a free second
// batch; gear never doubles.
CraftOutcome craft(const Recipe& r, ItemBag& bag, int skillLevel, RecipeMask taught,
                   uint32_t& rng, int* stokeCharges = nullptr);

} // namespace rpg
} // namespace core
