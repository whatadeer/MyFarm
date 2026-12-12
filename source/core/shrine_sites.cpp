#include "core/shrine_sites.h"

#include <cmath>

#include "core/chunk.h"

namespace core {
namespace rpg {

namespace {
// The Bloom shrine sits just past the quiet heartland core, a walk from
// spawn; the others are wherever their biome begins along the ray.
constexpr int kMinRadius[kSchoolCount] = {60, 40, 40, 40};
constexpr int kMaxRadius = 600;
constexpr int kRadiusStep = 6;
constexpr int kDirections = 24;
} // namespace

Climate shrineClimate(School s) {
    switch (s) {
        case School::Bloom: return Climate::Meadow;
        case School::Frost: return Climate::Snow;
        case School::Ember: return Climate::Pine;
        case School::Hollow: return Climate::Fall;
        case School::None: break;
    }
    return Climate::Meadow;
}

ShrineSite shrineSite(uint32_t worldSeed, School s) {
    ShrineSite site;
    int idx = static_cast<int>(s);
    if (idx < 0 || idx >= kSchoolCount) return site;
    Climate want = shrineClimate(s);
    // Each school starts its sweep at its own seed-dependent angle.
    uint32_t h = worldSeed * 2654435761u + static_cast<uint32_t>(idx) * 40503u;
    int start = static_cast<int>(h % kDirections);
    for (int r = kMinRadius[idx]; r <= kMaxRadius; r += kRadiusStep) {
        for (int k = 0; k < kDirections; k++) {
            double a = 2.0 * 3.14159265358979 * ((start + k) % kDirections) / kDirections;
            int32_t x = static_cast<int32_t>(std::lround(std::cos(a) * r));
            int32_t y = static_cast<int32_t>(std::lround(std::sin(a) * r));
            if (climateOf(biomeAt(worldSeed, x, y)) == want) {
                site.x = x;
                site.y = y;
                site.found = true;
                return site;
            }
        }
    }
    return site;
}

} // namespace rpg
} // namespace core
