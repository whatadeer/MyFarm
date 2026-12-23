// Host-native tests for core/critters: the neighborhood register and
// the wander brain.
#include "core/critters.h"

#include <cmath>

#include "minitest.h"

using core::Biome;
using core::WildAnimal;

static WildAnimal spawnOne(bool nearWater, Biome b, bool farOut, uint32_t& rng) {
    WildAnimal w = {};
    core::pickWildSpawn(w, nearWater, b, farOut, rng);
    return w;
}

static void test_register_respects_place() {
    uint32_t rng = 99;
    bool sawFrog = false, sawWolf = false, sawDeer = false, sawFox = false;
    for (int i = 0; i < 4000; i++) {
        // Meadow near spawn, dry: barnyard + slimes only.
        WildAnimal m = spawnOne(false, Biome::Meadow, false, rng);
        CHECK(m.kind == 0 || m.kind == 1 || m.kind == 4 || m.kind == 7 || m.kind == 8 ||
              m.kind == 9);
        // A pondside meadow can also produce frogs - and nothing woodsy.
        WildAnimal p = spawnOne(true, Biome::Meadow, false, rng);
        CHECK(p.kind != 5 && p.kind != 6 && p.kind != 10 && p.kind != 11);
        sawFrog = sawFrog || p.kind == 2;
        // Far pines: the full cast, wolves included.
        WildAnimal f = spawnOne(false, Biome::Pine, true, rng);
        sawWolf = sawWolf || f.kind == 6;
        sawDeer = sawDeer || f.kind == 11;
        sawFox = sawFox || f.kind == 5;
        if (f.kind == 5) CHECK(f.variant == 0); // arctic coat is Snow-only
    }
    CHECK(sawFrog);
    CHECK(sawWolf);
    CHECK(sawDeer);
    CHECK(sawFox);
    // Snowlands foxes and deer wear the pale coat. (Snow counts as
    // piney-woodsy, so wolves and shroomlings roam there too.)
    for (int i = 0; i < 2000; i++) {
        WildAnimal s = spawnOne(false, Biome::Snow, true, rng);
        if (s.kind == 5 || s.kind == 11) CHECK(s.variant == 1);
    }
}

static void test_wolves_need_far_pines() {
    uint32_t rng = 7;
    for (int i = 0; i < 4000; i++) {
        CHECK(spawnOne(false, Biome::Pine, false, rng).kind != 6);  // near: no wolves
        CHECK(spawnOne(false, Biome::Meadow, true, rng).kind != 6); // far meadow: none
    }
}

// Step callbacks for the wander brain.
static bool stepAlways(const void*, const WildAnimal&, int32_t, int32_t) { return true; }
static bool stepNever(const void*, const WildAnimal&, int32_t, int32_t) { return false; }

static void test_wander_think_and_glide() {
    uint32_t rng = 31;
    WildAnimal w = {};
    w.kind = 0;
    w.x = w.tx = 10.5f;
    w.y = w.ty = 10.5f;
    w.moveTimer = 0.0f; // think immediately

    // Blocked everywhere: the timer resets but the target stays put.
    core::wildAnimalTick(w, 0.016f, stepNever, nullptr, rng);
    CHECK(w.moveTimer > 0.0f);
    CHECK(w.tx == 10.5f && w.ty == 10.5f);

    // Open ground: the think picks an adjacent tile center and the glide
    // moves toward it at the wander pace, flipping the art to match.
    w.moveTimer = 0.0f;
    core::wildAnimalTick(w, 0.016f, stepAlways, nullptr, rng);
    float ddx = w.tx - 10.5f, ddy = w.ty - 10.5f;
    CHECK(std::fabs(ddx) + std::fabs(ddy) == 1.0f); // one orthogonal step
    for (int i = 0; i < 300; i++) core::wildAnimalTick(w, 0.016f, stepNever, nullptr, rng);
    CHECK(std::fabs(w.x - w.tx) < 0.05f && std::fabs(w.y - w.ty) < 0.05f);
    if (ddx < 0) CHECK(w.faceLeft);
    if (ddx > 0) CHECK(!w.faceLeft);
}

static void test_fall_woods_crowd() {
    // The Fall biome adds field mice (three coats) any time and ghosts
    // only at night; the register elsewhere never produces either.
    uint32_t rng = 1234;
    int mice = 0, ghostsDay = 0, ghostsNight = 0;
    bool coats[3] = {false, false, false};
    for (int i = 0; i < 3000; i++) {
        WildAnimal day = {};
        core::pickWildSpawn(day, false, Biome::Fall, true, rng, false);
        if (day.kind == 12) {
            mice++;
            CHECK(day.variant < 3);
            coats[day.variant % 3] = true;
        }
        if (day.kind == 13) ghostsDay++;
        WildAnimal night = {};
        core::pickWildSpawn(night, false, Biome::Fall, true, rng, true);
        if (night.kind == 13) ghostsNight++;
        WildAnimal meadow = {};
        core::pickWildSpawn(meadow, false, Biome::Meadow, true, rng, true);
        CHECK(meadow.kind != 12 && meadow.kind != 13);
    }
    CHECK(mice > 600);
    CHECK(coats[0] && coats[1] && coats[2]);
    CHECK(ghostsDay == 0);
    CHECK(ghostsNight > 600);
    // Ghosts fade at dawn; nobody else does.
    WildAnimal g = {};
    g.kind = 13;
    CHECK(core::ghostFadesAtDawn(g, false));
    CHECK(!core::ghostFadesAtDawn(g, true));
    g.kind = 12;
    CHECK(!core::ghostFadesAtDawn(g, false));
}

static void test_taming_rulebook_covers_every_kind() {
    // Every kind the spawn register can produce is either tameable (has
    // a rulebook row) or politely refuses (has a flavor line) - never
    // silence, never both.
    static const uint8_t kTameable[] = {0, 1, 4, 7, 8};
    for (uint8_t kind = 0; kind <= 13; kind++) {
        bool tameable = false;
        for (uint8_t t : kTameable) tameable = tameable || t == kind;
        if (tameable) {
            CHECK(core::untameableLine(kind) == nullptr);
            const core::TameRules& r = core::tameRulesFor(kind);
            CHECK(r.tastes != nullptr);
            CHECK(r.need > 0);
            CHECK(r.capacity > 0);
            CHECK(r.minHerding >= 1);
            CHECK(r.speciesName != nullptr && r.homeName != nullptr);
        } else {
            CHECK(core::untameableLine(kind) != nullptr);
        }
    }
    // The homes are what the README promises.
    CHECK(core::tameRulesFor(0).home == core::Placed::Coop);   // chickens
    CHECK(core::tameRulesFor(1).home == core::Placed::Barn);   // cows
    CHECK(core::tameRulesFor(4).home == core::Placed::Barn);   // pigs
    CHECK(core::tameRulesFor(7).home == core::Placed::Barn);   // alpacas
    CHECK(core::tameRulesFor(8).home == core::Placed::Camp);   // the cat moves in at Camp
    // Chickens are the starter tame: no real Herding gate.
    CHECK(core::tameRulesFor(0).minHerding == 1);
    // Unknown kinds read as cows, like the old switch's default.
    CHECK(core::tameRulesFor(99).species == core::AnimalSpecies::Cow);
}

static void test_big_fish() {
    // Rare, and carved out of the existing roll: when it isn't big, the
    // parity choice (medium/small) is exactly the old roll % 2.
    int big = 0;
    for (uint32_t r = 0; r < 120000; r++) {
        uint8_t v = core::ambientFishVariant(r * 2654435761u);
        CHECK(v <= 2);
        if (v == 2) big++;
        else CHECK(v == (r * 2654435761u) % 2);
    }
    double rate = big / 120000.0, want = 1.0 / core::kBigFishOneIn;
    CHECK(rate > want * 0.8 && rate < want * 1.2);
    // Deterministic per roll.
    CHECK(core::ambientFishVariant(12345) == core::ambientFishVariant(12345));

    // It circles on the spot: no movement, and no RNG consumed.
    WildAnimal w = {};
    w.kind = 3;
    w.variant = 2;
    w.x = w.tx = 4.5f;
    w.y = w.ty = 6.5f;
    w.moveTimer = 0.0f;
    uint32_t rng = 99, before = rng;
    for (int i = 0; i < 200; i++) core::wildAnimalTick(w, 0.016f, stepAlways, nullptr, rng);
    CHECK(rng == before);
    CHECK(w.x == 4.5f && w.y == 6.5f);
    CHECK(core::isBigFish(w));
    w.variant = 1;
    CHECK(!core::isBigFish(w));
}

int main() {
    printf("test_critters:\n");
    RUN(test_register_respects_place);
    RUN(test_wolves_need_far_pines);
    RUN(test_wander_think_and_glide);
    RUN(test_fall_woods_crowd);
    RUN(test_taming_rulebook_covers_every_kind);
    RUN(test_big_fish);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
