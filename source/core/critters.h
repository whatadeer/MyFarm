#pragma once

#include <cstdint>

#include "core/balance.h"
#include "core/chunk.h"
#include "core/game_state.h"
#include "core/item_db.h"

// Wild-animal ambience: the spawn register, the wander brain, and the
// taming rulebook, pure and host-tested. The scene owns spawn PLACEMENT
// (world scans), the despawn radius, the tame's home search, and
// everything audiovisual.

namespace core {

// The registry. Kinds 0/1/4/7/8 are tameable (chicken, cow, pig,
// alpaca, cat); the rest are scenery with opinions.
//  0 chicken  1 cow  2 frog  3 ambient fish  4 pig   5 fox
//  6 wolf     7 alpaca  8 cat  9 wild slime  10 shroomling  11 deer
// 12 mouse (black/grey/white)  13 ghost (Fall biome, night only)
struct WildAnimal {
    uint8_t kind;
    uint8_t variant; // color art index (0 = classic, 1+ = recolors)
    float x, y;      // feet center, world coords
    float tx, ty;    // wander target
    float moveTimer;
    bool faceLeft = false; // mirror the art when heading left
    int reqT = 0; // frames left on the "I want..." speech bubble
    ItemId reqFood = kItemNone; // which of its two tastes the bubble
                                // shows, rolled fresh per ask
};

// The neighborhood register: given where we are (biome, near a pond,
// far from spawn), who turns up? Fills kind + variant, consuming the
// same RNG draws in the same order the scene always did.
// `night`: ghosts only walk the Fall woods after dark (and the scene
// sends them home at dawn - see ghostFadesAtDawn).
void pickWildSpawn(WildAnimal& w, bool nearWater, Biome biome, bool farOut,
                   uint32_t& rngState, bool night = false);

// Ambient fish art from the one RNG roll the scene already draws per
// fish: 0 = medium, 1 = small (roll parity, as always), 2 = the rare big
// fish (1 in kBigFishOneIn), which circles in place instead of wandering.
uint8_t ambientFishVariant(uint32_t roll);
inline bool isBigFish(const WildAnimal& w) { return w.kind == 3 && w.variant == 2; }

// Ghosts are creatures of the night: true when this one should vanish.
inline bool ghostFadesAtDawn(const WildAnimal& w, bool night) { return w.kind == 13 && !night; }

// Step-legality callback: may `w` set its wander target onto tile
// (nx, ny)? The scene answers with blocksMovement + the cliff rule
// (fish instead require open unfrozen water). Plain function pointer +
// context, wall_autotile-style - no <functional> in core/.
using StepFn = bool (*)(const void* ctx, const WildAnimal& w, int32_t nx, int32_t ny);

// One wander tick: think (retarget on the move timer) + glide toward
// the target + facing. Everything but the legality answer is decided
// here.
void wildAnimalTick(WildAnimal& w, float dt, StepFn stepOk, const void* ctx,
                    uint32_t& rngState);

// --- Taming rulebook --------------------------------------------------------
// Per-species tame rules: palate table, food count, Herding gate, and
// which building (with what capacity) the newcomer moves into. Data here
// so a new species is a row, not scene code; the scene keeps the home
// search, the food hand-over, and the fanfare.
struct TameRules {
    AnimalSpecies species;
    const AnimalTaste* tastes;
    int need;
    int minHerding;
    Placed home;
    int capacity;
    const char* speciesName;
    const char* homeName;
};

// The refusal line for kinds that can never be tamed (frogs, foxes...),
// or nullptr for the barnyard species that can.
const char* untameableLine(uint8_t kind);

// The rulebook row for a tameable kind. Unknown kinds read as cows,
// exactly as the scene's old switch defaulted.
const TameRules& tameRulesFor(uint8_t kind);

} // namespace core
