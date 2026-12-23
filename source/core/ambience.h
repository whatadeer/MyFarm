#pragma once

#include <array>
#include <cstdint>

#include "core/audio_mix.h"
#include "core/synth.h"

// Procedural ambience bed: birds by day, crickets at night, rain, wind in
// the Snowlands, drips in the mine, fire crackle near a campfire. Each
// layer is synthesised (no clips, so it costs no romfs or RAM and never
// audibly loops) and has a gain that slews toward a target derived from
// the game state, so walking from a meadow into the Snowlands, nightfall,
// or a rain front arriving all crossfade over a few seconds instead of
// switching.
//
// The scene only describes the world (AmbienceState); ambienceTargets()
// decides what that should sound like. Both are host-tested.
namespace core {

enum class Region : uint8_t { Meadow = 0, Birch, Cherry, Pine, Snow, Fall, Count };

// How far away a campfire can still be heard, in tiles.
constexpr float kFireHearTiles = 7.0f;

struct AmbienceState {
    Region region = Region::Meadow;
    float darkness = 0.0f;      // 0 day .. 1 deep night (core::darkness())
    bool raining = false;       // falls as snow in the Snowlands
    bool inMine = false;
    bool indoors = false;       // muffles whatever is outside
    float fireDistance = -1.0f; // tiles to the nearest lit campfire; < 0 = none
    bool silent = false;        // no bed at all (the title screen)
};

inline bool operator==(const AmbienceState& a, const AmbienceState& b) {
    return a.region == b.region && a.darkness == b.darkness && a.raining == b.raining &&
           a.inMine == b.inMine && a.indoors == b.indoors && a.fireDistance == b.fireDistance &&
           a.silent == b.silent;
}

enum class AmbLayer : uint8_t { Birds = 0, Crickets, Rain, Wind, Drips, Fire, Count };
constexpr int kAmbLayers = static_cast<int>(AmbLayer::Count);

using AmbienceMix = std::array<float, kAmbLayers>;

// The 0..1 gain each layer should settle at for this state.
AmbienceMix ambienceTargets(const AmbienceState& state);

class Ambience : public audio::StereoSource {
public:
    Ambience(uint32_t sampleRate, uint32_t seed);

    void setState(const AmbienceState& state);
    // Seconds for a layer to fade fully in or out (default 3).
    void setCrossfadeSeconds(float seconds);
    float layerGain(AmbLayer layer) const { return gain_[static_cast<int>(layer)]; }
    float layerTarget(AmbLayer layer) const { return target_[static_cast<int>(layer)]; }

    void render(float* lr, uint32_t frames) override;

private:
    struct Chirp {
        bool on = false;
        uint32_t age = 0, len = 0;
        float f0 = 0.0f, f1 = 0.0f, phase = 0.0f, amp = 0.0f, gl = 0.0f, gr = 0.0f, wobble = 0.0f;
    };
    struct Bird {
        uint32_t wait = 0;     // frames until the next note
        int notesLeft = 0;     // notes left in the current phrase
        float pitch = 3000.0f; // phrase base pitch
        float pan = 0.0f;
        Chirp chirp;
    };
    struct Cricket {
        float freq = 4300.0f, phase = 0.0f, pan = 0.0f;
        uint32_t period = 0, pos = 0, pulses = 3, pulseLen = 0;
    };

    float birds(float& r);
    float crickets(float& r);
    void rain(float& l, float& r);
    void wind(float& l, float& r);
    float drips(float& r);
    void fire(float& l, float& r);
    void startBirdNote(Bird& b);

    uint32_t sampleRate_;
    float sr_;
    AmbienceState state_;
    float target_[kAmbLayers] = {};
    float gain_[kAmbLayers] = {};
    float slew_;
    synth::Noise rng_;
    synth::Noise noiseL_, noiseR_;
    Bird birds_[2];
    Cricket crickets_[2];
    // rain
    synth::OnePole rainLpL_, rainLpR_, rainHpL_, rainHpR_;
    float dropEnv_ = 0.0f, dropPan_ = 0.0f, dropFreq_ = 0.0f, dropPhase_ = 0.0f;
    // wind
    synth::Svf windL_, windR_;
    float windWalk_[2] = {0.0f, 0.0f}, windGust_ = 0.5f;
    uint32_t windCtl_ = 0;
    // drips (+ a short cave echo)
    uint32_t dripWait_ = 0;
    float dripEnv_ = 0.0f, dripFreq_ = 0.0f, dripPhase_ = 0.0f, dripPan_ = 0.0f;
    float echo_[8192] = {};
    uint32_t echoLen_ = 1, echoPos_ = 0;
    // fire
    synth::OnePole fireLow_, fireHp_;
    float popEnv_ = 0.0f, popPan_ = 0.0f;
    // indoors muffling
    synth::OnePole muffleL_, muffleR_;
    float muffle_ = 1.0f; // 1 = open air .. 0.15 = through walls
};

} // namespace core
