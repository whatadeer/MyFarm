#include "core/critters.h"

#include <cmath>

namespace core {

static uint32_t xorshift32(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

void pickWildSpawn(WildAnimal& w, bool nearWater, Biome biome, bool farOut,
                   uint32_t& rngState, bool night) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

    // The autumn woods have their own crowd: field mice in three coats
    // by day and night, ghosts drifting about after dark. Everyone else
    // falls through to the usual register below.
    if (biome == Biome::Fall) {
        uint32_t fallRoll = rnd() % 100;
        if (night && fallRoll < kGhostNightPct) {
            w.kind = 13;
            w.variant = 0;
            return;
        }
        if (fallRoll >= 100 - kMouseFallPct) {
            w.kind = 12;
            w.variant = static_cast<uint8_t>(rnd() % 3);
            return;
        }
    }

    // Frogs by ponds, wolves in the far pines, foxes anywhere far,
    // slimes and shroomlings as rare oddities, then the barnyard crowd.
    bool piney = biome == Biome::Pine || biome == Biome::Snow;
    bool woodsy = biome == Biome::Birch || biome == Biome::Cherry || piney;
    uint32_t roll = rnd() % 100;
    if (nearWater && roll >= 60) {
        w.kind = 2; // frog
        w.variant = static_cast<uint8_t>(rnd() % 2);
    } else if (piney && farOut && roll < 8) {
        w.kind = 6; // wolf stalks the pines
        w.variant = static_cast<uint8_t>(rnd() % 2);
    } else if (farOut && roll < 15) {
        w.kind = 5; // fox (arctic coat in the Snowlands)
        w.variant = biome == Biome::Snow ? 1 : 0;
    } else if (roll < 19) {
        w.kind = 9; // wild slime, escaped the mine (5 flavors)
        w.variant = static_cast<uint8_t>(rnd() % 5);
    } else if (woodsy && roll < 23) {
        w.kind = 10; // shroomling on a woodland stroll
        w.variant = static_cast<uint8_t>(rnd() % 2);
    } else if (woodsy && roll < 28) {
        w.kind = 11; // a deer, of course (pale coat up north)
        w.variant = biome == Biome::Snow ? 1 : 0;
    } else if (roll < 40) {
        w.kind = 4; // pig
        w.variant = static_cast<uint8_t>(rnd() % 5);
    } else if (roll < 48) {
        w.kind = 7; // alpaca
        w.variant = static_cast<uint8_t>(rnd() % 2);
    } else if (roll < 56) {
        w.kind = 8; // cat
        w.variant = static_cast<uint8_t>(rnd() % 3);
    } else if (roll < 72) {
        w.kind = 1; // cow
        w.variant = static_cast<uint8_t>(rnd() % 5);
    } else {
        w.kind = 0; // chicken
        w.variant = static_cast<uint8_t>(rnd() % 5);
    }
}

uint8_t ambientFishVariant(uint32_t roll) {
    if ((roll / 2) % static_cast<uint32_t>(kBigFishOneIn) == 0) return 2;
    return static_cast<uint8_t>(roll % 2);
}

void wildAnimalTick(WildAnimal& w, float dt, StepFn stepOk, const void* ctx,
                    uint32_t& rngState) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

    // The big fish swims its circles on the spot - the 15-frame art
    // carries the motion. No think, no RNG draw.
    if (isBigFish(w)) return;

    w.moveTimer -= dt;
    if (w.moveTimer <= 0.0f) {
        w.moveTimer = 2.0f + static_cast<float>(rnd() % 20) / 10.0f;
        static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        const int* d = dirs[rnd() % 4];
        int32_t nx = static_cast<int32_t>(std::floor(w.x)) + d[0];
        int32_t ny = static_cast<int32_t>(std::floor(w.y)) + d[1];
        if (stepOk(ctx, w, nx, ny)) {
            w.tx = static_cast<float>(nx) + 0.5f;
            w.ty = static_cast<float>(ny) + 0.5f;
        }
    }

    float mdx = w.tx - w.x;
    float mdy = w.ty - w.y;
    float len = std::sqrt(mdx * mdx + mdy * mdy);
    if (len > 0.02f) {
        float step = 1.5f * dt;
        if (step > len) step = len;
        w.x += mdx / len * step;
        w.y += mdy / len * step;
        if (mdx < -0.02f) w.faceLeft = true;
        else if (mdx > 0.02f) w.faceLeft = false;
    }
}

const char* untameableLine(uint8_t kind) {
    switch (kind) {
        case 2: return "Ribbit! (frogs are free spirits)";
        case 3: return "It darts away! (try the Fishing Rod)";
        case 5: return "The fox is far too sly for taming!";
        case 6: return "The wolf regards you coolly. Best walk on.";
        case 9: return "Squish! It jiggles contentedly.";
        case 10: return "The shroomling toddles off - not the taming kind.";
        case 11: return "The deer bows its antlers politely, then bounds away.";
        case 12: return "Squeak! The mouse is gone in a blink.";
        case 13: return "Boo! The ghost giggles and drifts through you.";
        default: return nullptr;
    }
}

const TameRules& tameRulesFor(uint8_t kind) {
    static const TameRules kChicken = {AnimalSpecies::Chicken, kChickenTastes, kTameFoodChicken,
                                       1, Placed::Coop, kCoopCapacity, "chickens", "Coop"};
    static const TameRules kPig = {AnimalSpecies::Pig, kPigTastes, kTameFoodPig,
                                   kTamePigMinHerding, Placed::Barn, kBarnCapacity, "pigs",
                                   "Barn"};
    static const TameRules kAlpaca = {AnimalSpecies::Alpaca, kAlpacaTastes, kTameFoodAlpaca,
                                      kTameAlpacaMinHerding, Placed::Barn, kBarnCapacity,
                                      "alpacas", "Barn"};
    static const TameRules kCat = {AnimalSpecies::Cat, kCatTastes, kTameFoodCat,
                                   kTameCatMinHerding, Placed::Camp, kCampCatCapacity, "cats",
                                   "Camp"};
    static const TameRules kCow = {AnimalSpecies::Cow, kCowTastes, kTameFoodCow,
                                   kTameCowMinHerding, Placed::Barn, kBarnCapacity, "cows",
                                   "Barn"};
    switch (kind) {
        case 0: return kChicken;
        case 4: return kPig;
        case 7: return kAlpaca;
        case 8: return kCat;
        default: return kCow;
    }
}

} // namespace core
