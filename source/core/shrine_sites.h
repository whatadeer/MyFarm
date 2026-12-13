#pragma once

#include <cstdint>

#include "core/rpg_balance.h"

// Where each school's ruined shrine stands (docs/design/rpg.md, phase 7).
// Pure function of the world seed: a ray search out from spawn for the
// first spot in the school's home biome, far enough out that finding it
// takes some walking. The scene stamps Placed::Shrine there.

namespace core {
namespace rpg {

struct ShrineSite {
    int32_t x = 0;
    int32_t y = 0;
    bool found = false;
};

// Bloom -> Meadow, Frost -> Snowlands, Ember -> Pine, Hollow -> Fall.
Climate shrineClimate(School s);
ShrineSite shrineSite(uint32_t worldSeed, School s);

} // namespace rpg
} // namespace core
