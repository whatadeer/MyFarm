// Host-native tests for source/core/ambience.h: which layers each world
// state asks for, how they crossfade, and that the bed renders sanely.
#include <cmath>
#include <vector>

#include "core/ambience.h"
#include "minitest.h"

using namespace core;

static float t(const AmbienceMix& m, AmbLayer l) { return m[static_cast<size_t>(l)]; }

static void test_day_and_night() {
    AmbienceState s;
    s.darkness = 0.0f;
    AmbienceMix day = ambienceTargets(s);
    CHECK(t(day, AmbLayer::Birds) > 0.8f);
    CHECK(t(day, AmbLayer::Crickets) == 0.0f);
    CHECK(t(day, AmbLayer::Rain) == 0.0f);
    CHECK(t(day, AmbLayer::Drips) == 0.0f);
    CHECK(t(day, AmbLayer::Fire) == 0.0f);
    s.darkness = 1.0f;
    AmbienceMix night = ambienceTargets(s);
    CHECK(t(night, AmbLayer::Birds) == 0.0f);
    CHECK(t(night, AmbLayer::Crickets) > 0.8f);
    // Dusk: both, partially.
    s.darkness = 0.5f;
    AmbienceMix dusk = ambienceTargets(s);
    CHECK(t(dusk, AmbLayer::Birds) > 0.2f && t(dusk, AmbLayer::Birds) < 0.8f);
    CHECK(t(dusk, AmbLayer::Crickets) > 0.2f && t(dusk, AmbLayer::Crickets) < 0.8f);
}

static void test_weather_and_regions() {
    AmbienceState s;
    s.raining = true;
    AmbienceMix rain = ambienceTargets(s);
    CHECK(t(rain, AmbLayer::Rain) > 0.5f);
    CHECK(t(rain, AmbLayer::Birds) < 0.2f); // birds shelter

    s.region = Region::Snow;
    AmbienceMix blizzard = ambienceTargets(s);
    CHECK(t(blizzard, AmbLayer::Rain) == 0.0f); // it falls as snow
    CHECK(t(blizzard, AmbLayer::Wind) > 0.8f);
    s.raining = false;
    s.darkness = 1.0f;
    AmbienceMix snowNight = ambienceTargets(s);
    CHECK(t(snowNight, AmbLayer::Crickets) == 0.0f); // no crickets in the snow
    CHECK(t(snowNight, AmbLayer::Wind) > 0.5f);

    AmbienceState meadow;
    AmbienceState pine;
    pine.region = Region::Pine;
    CHECK(t(ambienceTargets(pine), AmbLayer::Wind) > t(ambienceTargets(meadow), AmbLayer::Wind));
}

static void test_mine_and_fire() {
    AmbienceState s;
    s.inMine = true;
    AmbienceMix mine = ambienceTargets(s);
    CHECK(t(mine, AmbLayer::Drips) > 0.5f);
    CHECK(t(mine, AmbLayer::Birds) == 0.0f);
    CHECK(t(mine, AmbLayer::Crickets) == 0.0f);
    CHECK(t(mine, AmbLayer::Rain) == 0.0f);
    s.raining = true; // weather can't reach the mine
    CHECK(t(ambienceTargets(s), AmbLayer::Rain) == 0.0f);

    AmbienceState f;
    f.fireDistance = 0.0f;
    float atFire = t(ambienceTargets(f), AmbLayer::Fire);
    f.fireDistance = 3.0f;
    float near = t(ambienceTargets(f), AmbLayer::Fire);
    f.fireDistance = 8.0f;
    float far = t(ambienceTargets(f), AmbLayer::Fire);
    CHECK(atFire == 1.0f);
    CHECK(near > 0.0f && near < atFire);
    CHECK(far == 0.0f);
}

static void test_indoors_muffles() {
    AmbienceState out;
    out.raining = true;
    AmbienceState in = out;
    in.indoors = true;
    CHECK(t(ambienceTargets(in), AmbLayer::Rain) < t(ambienceTargets(out), AmbLayer::Rain));
    CHECK(t(ambienceTargets(in), AmbLayer::Rain) > 0.0f); // still hear it on the roof
}

static void test_silent() {
    // The title screen: nothing at all, whatever else the state says.
    AmbienceState s;
    s.raining = true;
    s.fireDistance = 0.0f;
    s.silent = true;
    for (float g : ambienceTargets(s)) CHECK(g == 0.0f);
    s.inMine = true;
    for (float g : ambienceTargets(s)) CHECK(g == 0.0f);
}

static void renderFor(Ambience& a, float seconds, uint32_t sr, std::vector<float>* keep = nullptr) {
    uint32_t left = static_cast<uint32_t>(seconds * sr);
    std::vector<float> buf(2 * 1024);
    while (left) {
        uint32_t n = left < 1024 ? left : 1024;
        a.render(buf.data(), n);
        if (keep) keep->insert(keep->end(), buf.begin(), buf.begin() + 2 * n);
        left -= n;
    }
}

static void test_layers_crossfade() {
    const uint32_t sr = 11025;
    Ambience a(sr, 1);
    AmbienceState day;
    a.setState(day);
    renderFor(a, 4.0f, sr);
    CHECK(a.layerGain(AmbLayer::Birds) == a.layerTarget(AmbLayer::Birds));
    AmbienceState night;
    night.darkness = 1.0f;
    a.setState(night);
    renderFor(a, 1.0f, sr);
    // Mid-crossfade: birds partly out, crickets partly in.
    CHECK(a.layerGain(AmbLayer::Birds) > 0.2f && a.layerGain(AmbLayer::Birds) < 0.9f);
    CHECK(a.layerGain(AmbLayer::Crickets) > 0.1f && a.layerGain(AmbLayer::Crickets) < 0.8f);
    renderFor(a, 3.0f, sr);
    CHECK(a.layerGain(AmbLayer::Birds) == 0.0f);
    CHECK(a.layerGain(AmbLayer::Crickets) == a.layerTarget(AmbLayer::Crickets));
}

static void test_every_layer_renders_sanely() {
    const uint32_t sr = 11025;
    AmbienceState states[5];
    states[1].darkness = 1.0f;
    states[2].raining = true;
    states[3].region = Region::Snow;
    states[3].raining = true;
    states[4].inMine = true;
    states[4].fireDistance = 1.0f;
    for (const AmbienceState& s : states) {
        Ambience a(sr, 9);
        a.setState(s);
        std::vector<float> out;
        renderFor(a, 6.0f, sr, &out);
        float peak = 0.0f;
        double energy = 0.0;
        bool finite = true;
        for (float v : out) {
            finite = finite && std::isfinite(v);
            peak = std::max(peak, std::fabs(v));
            energy += v * v;
        }
        CHECK(finite);
        CHECK(peak < 1.0f);
        CHECK(energy > 0.1);
    }
}

static void test_deterministic() {
    const uint32_t sr = 11025;
    Ambience a(sr, 5), b(sr, 5);
    AmbienceState s;
    s.raining = true;
    s.darkness = 0.4f;
    a.setState(s);
    b.setState(s);
    std::vector<float> x, y;
    renderFor(a, 2.0f, sr, &x);
    renderFor(b, 2.0f, sr, &y);
    CHECK(x == y);
}

int main() {
    printf("test_ambience:\n");
    RUN(test_day_and_night);
    RUN(test_weather_and_regions);
    RUN(test_mine_and_fire);
    RUN(test_indoors_muffles);
    RUN(test_silent);
    RUN(test_layers_crossfade);
    RUN(test_every_layer_renders_sanely);
    RUN(test_deterministic);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
