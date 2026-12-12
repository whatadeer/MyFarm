#pragma once

#include <cstdint>
#include <vector>

#include "core/recipes.h"
#include "core/rpg_balance.h"

// Spirit villagers: the land's restless dead, calmed through Spiritcraft,
// move into the homes the player builds (Hut/Cottage/Manor). Each spirit
// keeps one open request - produce, dishes, potions, gear - and answering
// it earns its trust. Every answered request teaches something: a recipe,
// a blueprint, or (once a kind has nothing left to teach) a glyph seed.
// This is where the farm's output goes.

namespace core {
namespace rpg {

enum class SpiritKind : uint8_t {
    Farmer = 0,    // haunts the Meadow
    Herder = 1,    // Birch and Cherry
    Angler = 2,    // any shore
    Cook = 3,      // Pine (old campsites)
    Herbalist = 4, // Fall
    Smith = 5,     // Snowlands (and the mine mouth)
    Elder = 6,     // Fall, only once the Hollow Shrine is restored
    None = 255,
};
constexpr int kSpiritKindCount = 7;

struct SpiritKindDef {
    const char* name;
    int calmReq; // Spiritcraft level to calm one
};
const SpiritKindDef& spiritKindDef(SpiritKind k);

// What a spirit can teach.
enum class LessonType : uint8_t { Recipe, Blueprint };
struct Lesson {
    LessonType type;
    ItemId item; // the recipe's output, or the blueprint's placeable
};
// The kind's lessons, in teaching order.
const Lesson* lessonsOf(SpiritKind k, int* count);

// Blueprints are placeables that can only be built once taught.
enum class Blueprint : uint8_t { SpiritLantern = 0, HotSpring = 1 };
using BlueprintMask = uint8_t;

// One housed spirit (persists in the save).
struct Spirit {
    SpiritKind kind = SpiritKind::Farmer;
    uint32_t seed = 0;          // rolled when calmed: drives its requests
    uint8_t trust = 0;          // requests answered
    int64_t nextRequestAt = 0;  // wall clock
    int32_t homeX = 0, homeY = 0; // the home's overworld tile
};

// Everything the village knows (persists in the save).
struct VillageState {
    std::vector<Spirit> spirits;
    uint8_t lessonsTaught[kSpiritKindCount] = {}; // per kind, shared by all its spirits
    RecipeMask taughtRecipes = 0;
    BlueprintMask blueprints = 0;
};

int spiritCapacity(int huts, int cottages, int manors);

// --- Meeting spirits ------------------------------------------------------------
// Where a ghost might be: the climate, plus whether the spot is beside water.
// Returns the kind that appears, or None. Rolled on a night spawn check.
SpiritKind rollWanderingSpirit(Climate c, bool nearWater, bool hollowRestored, uint32_t& rng);

enum class CalmResult : uint8_t { Ok, LevelTooLow, NoSap, NoRoom };
CalmResult canCalm(const VillageState& v, SpiritKind k, int spiritLevel, float sap, int capacity);
// Calms the ghost and moves it into the home at (hx, hy): spends
// kCalmSapCost from `sap`, first request is ready at once.
CalmResult calmSpirit(VillageState& v, SpiritKind k, int spiritLevel, float& sap, int capacity,
                      uint32_t seed, int32_t hx, int32_t hy, int64_t now);

// --- Requests -------------------------------------------------------------------
struct SpiritRequest {
    bool ready = false; // false while the spirit is resting between requests
    ItemId item = kItemNone;
    uint8_t count = 0;
    uint8_t tier = 0;   // 0..2, rises with trust
};
// Deterministic from (seed, trust): the same spirit asks the same thing
// until it's answered, across saves.
SpiritRequest currentRequest(const Spirit& s, int64_t now);

struct RequestReward {
    bool ok = false;
    bool taught = false;
    Lesson lesson = {LessonType::Recipe, kItemNone};
    ItemId gift = kItemNone; // glyph seed or Sap Flasks when nothing is left to teach
    uint8_t giftCount = 0;
    int xp = 0;              // Spiritcraft
    int overflow = 0;        // gift that didn't fit in the bag: drop it nearby
};

// Answers the open request from `bag` (all-or-nothing). Trust +1, the
// spirit rests kSpiritRequestCooldownSec, and it teaches its kind's next
// lesson. `schoolsUnlocked` lets the gift be a glyph seed of an unlocked school.
RequestReward answerRequest(VillageState& v, Spirit& s, ItemBag& bag, int64_t now,
                            uint8_t schoolsUnlocked, uint32_t& rng);

// Blueprint gates for kBuildables.
inline bool knowsBlueprint(const VillageState& v, Blueprint b) {
    return (v.blueprints >> static_cast<int>(b)) & 1;
}

} // namespace rpg
} // namespace core
