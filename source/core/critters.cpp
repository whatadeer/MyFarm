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
                   uint32_t& rngState) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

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

void wildAnimalTick(WildAnimal& w, float dt, StepFn stepOk, const void* ctx,
                    uint32_t& rngState) {
    auto rnd = [&rngState]() { return xorshift32(rngState); };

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

} // namespace core
