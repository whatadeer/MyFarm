// Host tests for core/shrine_sites: each school's shrine lands in its own
// biome, the same place every time for a seed, and Bloom's sits outside
// the quiet heartland core but within an easy walk.
#include <cstdlib>

#include "core/chunk.h"
#include "core/shrine_sites.h"
#include "minitest.h"

using namespace core::rpg;

static void test_sites_land_in_their_biome() {
    for (uint32_t seed : {1u, 42u, 12345u, 987654321u}) {
        for (int s = 0; s < kSchoolCount; s++) {
            School school = static_cast<School>(s);
            ShrineSite a = shrineSite(seed, school);
            CHECK(a.found);
            CHECK(climateOf(core::biomeAt(seed, a.x, a.y)) == shrineClimate(school));
            ShrineSite b = shrineSite(seed, school);
            CHECK(a.x == b.x && a.y == b.y);
        }
        ShrineSite bloom = shrineSite(seed, School::Bloom);
        int d = std::abs(bloom.x) > std::abs(bloom.y) ? std::abs(bloom.x) : std::abs(bloom.y);
        CHECK(d >= 40 && d <= 200);
    }
}

int main() {
    printf("test_shrine_sites:\n");
    RUN(test_sites_land_in_their_biome);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
