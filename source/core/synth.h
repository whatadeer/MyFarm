#pragma once

#include <cmath>
#include <cstdint>

// Small, cheap DSP building blocks shared by the music synth (music.cpp)
// and the procedural ambience (ambience.cpp). Header-only and allocation-
// free; everything is deterministic (no global RNG), so the same input
// always renders the same samples - which is what the tests pin.
//
// Cost budget: the 3DS's ARM11 has a VFP but no NEON, so per-sample work
// sticks to a handful of multiply-adds: table lookups instead of sinf(),
// one-pole filters, and PolyBLEP (two branches per sample) for the only
// waveform with hard edges.
namespace core {
namespace synth {

constexpr float kTwoPi = 6.28318530718f;

// 1024-point sine table with linear interpolation (~ -100dB error, far
// below what 16-bit output can show). `phase` is in cycles, any value.
float sine(float phase);

inline float midiToHz(float midi) { return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f); }

// xorshift32 white noise in [-1, 1).
struct Noise {
    uint32_t s;
    explicit Noise(uint32_t seed = 0x1234567u) : s(seed ? seed : 0x9E3779B9u) {}
    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(static_cast<int32_t>(s)) * (1.0f / 2147483648.0f);
    }
    float uniform() { return next() * 0.5f + 0.5f; } // [0, 1)
};

// PolyBLEP residual: subtract from a naive step at phase wrap to remove
// most of the aliasing a raw square/pulse wave produces. t = phase in
// [0,1), dt = phase increment per sample.
inline float polyBlep(float t, float dt) {
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

// Band-limited pulse, duty in (0,1). Advances `phase` (cycles, [0,1)).
inline float pulse(float& phase, float dt, float duty) {
    float t = phase;
    float v = (t < duty ? 1.0f : -1.0f);
    v += polyBlep(t, dt);
    float t2 = t - duty;
    if (t2 < 0.0f) t2 += 1.0f;
    v -= polyBlep(t2, dt);
    phase += dt;
    if (phase >= 1.0f) phase -= 1.0f;
    // Remove the DC offset a non-50% duty cycle carries.
    return v - (2.0f * duty - 1.0f);
}

// Naive triangle: its harmonics already fall at 12dB/octave, so aliasing
// at chiptune pitches is inaudible without correction.
inline float triangle(float& phase, float dt) {
    float t = phase;
    phase += dt;
    if (phase >= 1.0f) phase -= 1.0f;
    return 4.0f * (t < 0.5f ? t : 1.0f - t) - 1.0f;
}

// One-pole low-pass. coefficient from cutoff: a = 1 - exp(-2 pi fc / fs).
struct OnePole {
    float z = 0.0f;
    float a = 1.0f;
    void setCutoff(float hz, float sampleRate) {
        float x = kTwoPi * hz / sampleRate;
        a = x >= 3.0f ? 1.0f : 1.0f - std::exp(-x);
    }
    float lp(float x) { return z += a * (x - z); }
    float hp(float x) { return x - lp(x); }
};

// Chamberlin state-variable filter; band-pass output, cheap resonance.
struct Svf {
    float low = 0.0f, band = 0.0f;
    float f = 0.1f, q = 0.5f; // q = 1/Q damping
    void set(float hz, float damping, float sampleRate) {
        float x = 2.0f * std::sin(3.14159265f * (hz < sampleRate * 0.2f ? hz : sampleRate * 0.2f) / sampleRate);
        f = x;
        q = damping;
    }
    float bp(float x) {
        low += f * band;
        float high = x - low - q * band;
        band += f * high;
        return band;
    }
};

// ADSR envelope. Linear attack, exponential decay toward sustain,
// exponential release. Times are time constants in seconds.
struct Adsr {
    enum Stage : uint8_t { Attack, Decay, Sustain, Release, Done };
    float attackStep = 1.0f, decayCoef = 0.0f, sustain = 1.0f, releaseCoef = 0.0f;
    float level = 0.0f;
    Stage stage = Done;

    void set(float a, float d, float s, float r, float sampleRate) {
        attackStep = 1.0f / ((a > 0.0005f ? a : 0.0005f) * sampleRate);
        decayCoef = std::exp(-1.0f / ((d > 0.001f ? d : 0.001f) * sampleRate));
        sustain = s;
        releaseCoef = std::exp(-1.0f / ((r > 0.001f ? r : 0.001f) * sampleRate));
    }
    void gateOn() {
        stage = Attack;
        level = 0.0f;
    }
    void gateOff() {
        if (stage != Done) stage = Release;
    }
    float next() {
        switch (stage) {
        case Attack:
            level += attackStep;
            if (level >= 1.0f) {
                level = 1.0f;
                stage = Decay;
            }
            break;
        case Decay:
            level = sustain + (level - sustain) * decayCoef;
            if (sustain <= 0.0f && level < 0.0005f) stage = Done;
            break;
        case Sustain:
            break;
        case Release:
            level *= releaseCoef;
            if (level < 0.0005f) {
                level = 0.0f;
                stage = Done;
            }
            break;
        case Done:
            level = 0.0f;
            break;
        }
        return level;
    }
    bool done() const { return stage == Done; }
};

// Equal-power pan gains for -1..+1.
inline void panGains(float pan, float& l, float& r) {
    float p = (pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan));
    float a = (p + 1.0f) * 0.25f; // cycles: 0..0.25 = 0..pi/2
    l = sine(a + 0.25f);          // cos
    r = sine(a);
}

} // namespace synth
} // namespace core
