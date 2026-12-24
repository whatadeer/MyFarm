#include "core/ambience.h"

#include <cmath>
#include <cstring>

namespace core {

namespace {

float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

float smoothstep(float e0, float e1, float x) {
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// Per-region character: how birdy, how cricket-y, how windy.
constexpr float kBirdRegion[] = {1.0f, 1.0f, 1.0f, 0.75f, 0.2f, 0.45f};
constexpr float kCricketRegion[] = {1.0f, 0.9f, 0.9f, 0.8f, 0.0f, 0.6f};
constexpr float kWindRegion[] = {0.08f, 0.10f, 0.08f, 0.22f, 0.60f, 0.30f};

} // namespace

AmbienceMix ambienceTargets(const AmbienceState& s) {
    AmbienceMix m{};
    if (s.silent) return m;
    int region = static_cast<int>(s.region);
    if (region < 0 || region >= static_cast<int>(Region::Count)) region = 0;
    const float fire = s.fireDistance >= 0.0f ? std::pow(clamp01(1.0f - s.fireDistance / kFireHearTiles), 1.5f) : 0.0f;
    m[static_cast<int>(AmbLayer::Fire)] = fire;

    if (s.inMine) {
        m[static_cast<int>(AmbLayer::Drips)] = 0.8f;
        m[static_cast<int>(AmbLayer::Wind)] = 0.12f; // a low draught through the shaft
        return m;
    }

    const float night = smoothstep(0.25f, 0.75f, s.darkness);
    const float day = 1.0f - night;
    const bool snow = s.region == Region::Snow;

    float birds = day * kBirdRegion[region] * (s.raining ? 0.12f : 1.0f);
    float crickets = night * kCricketRegion[region] * (s.raining ? 0.15f : 1.0f);
    float rain = (s.raining && !snow) ? 0.65f : 0.0f;
    float wind = kWindRegion[region] + (s.raining ? (snow ? 0.3f : 0.12f) : 0.0f) + night * 0.05f;

    if (s.indoors) {
        // Heard through the walls (render() also low-passes the bed).
        birds *= 0.5f;
        crickets *= 0.5f;
        rain *= 0.8f;
        wind *= 0.4f;
    }
    m[static_cast<int>(AmbLayer::Birds)] = clamp01(birds);
    m[static_cast<int>(AmbLayer::Crickets)] = clamp01(crickets);
    m[static_cast<int>(AmbLayer::Rain)] = clamp01(rain);
    m[static_cast<int>(AmbLayer::Wind)] = clamp01(wind);
    return m;
}

Ambience::Ambience(uint32_t sampleRate, uint32_t seed)
    : sampleRate_(sampleRate ? sampleRate : 22050),
      sr_(static_cast<float>(sampleRate_)),
      rng_(seed ^ 0x2545F491u),
      noiseL_(seed * 0x9E3779B1u + 1u),
      noiseR_(seed * 0x85EBCA6Bu + 7u) {
    setCrossfadeSeconds(3.0f);
    rainLpL_.setCutoff(2600.0f, sr_);
    rainLpR_.setCutoff(2400.0f, sr_);
    rainHpL_.setCutoff(500.0f, sr_);
    rainHpR_.setCutoff(450.0f, sr_);
    fireLow_.setCutoff(260.0f, sr_);
    fireHp_.setCutoff(1800.0f, sr_);
    muffleL_.setCutoff(700.0f, sr_);
    muffleR_.setCutoff(700.0f, sr_);
    windL_.set(400.0f, 0.3f, sr_);
    windR_.set(500.0f, 0.3f, sr_);
    echoLen_ = static_cast<uint32_t>(0.23f * sr_);
    if (echoLen_ >= sizeof(echo_) / sizeof(echo_[0])) echoLen_ = sizeof(echo_) / sizeof(echo_[0]) - 1;
    crickets_[0].freq = 4300.0f;
    crickets_[0].pan = -0.5f;
    crickets_[0].period = static_cast<uint32_t>(0.62f * sr_);
    crickets_[0].pulses = 3;
    crickets_[1].freq = 4680.0f;
    crickets_[1].pan = 0.55f;
    crickets_[1].period = static_cast<uint32_t>(0.81f * sr_);
    crickets_[1].pulses = 4;
    crickets_[1].pos = crickets_[1].period / 3;
    for (Cricket& c : crickets_) c.pulseLen = static_cast<uint32_t>(0.022f * sr_);
    birds_[0].wait = static_cast<uint32_t>(0.4f * sr_);
    birds_[1].wait = static_cast<uint32_t>(2.1f * sr_);
}

void Ambience::setCrossfadeSeconds(float seconds) {
    slew_ = 1.0f / ((seconds > 0.01f ? seconds : 0.01f) * sr_);
}

void Ambience::setState(const AmbienceState& state) {
    state_ = state;
    AmbienceMix t = ambienceTargets(state);
    for (int i = 0; i < kAmbLayers; i++) target_[i] = t[static_cast<size_t>(i)];
}

void Ambience::startBirdNote(Bird& b) {
    Chirp& c = b.chirp;
    c.on = true;
    c.age = 0;
    c.len = static_cast<uint32_t>((0.05f + 0.09f * rng_.uniform()) * sr_);
    c.f0 = b.pitch * (0.9f + 0.25f * rng_.uniform());
    c.f1 = c.f0 * (0.75f + 0.6f * rng_.uniform());
    c.wobble = (state_.region == Region::Cherry || rng_.uniform() < 0.2f) ? 0.06f : 0.0f;
    c.amp = 0.16f + 0.14f * rng_.uniform();
    c.phase = 0.0f;
    synth::panGains(b.pan, c.gl, c.gr);
}

float Ambience::birds(float& r) {
    float l = 0.0f;
    for (Bird& b : birds_) {
        Chirp& c = b.chirp;
        if (c.on) {
            float x = static_cast<float>(c.age) / static_cast<float>(c.len);
            float f = c.f0 + (c.f1 - c.f0) * x;
            if (c.wobble > 0.0f) f *= 1.0f + c.wobble * synth::sine(static_cast<float>(c.age) * 38.0f / sr_);
            float env = synth::sine(x * 0.5f); // half sine: 0 -> 1 -> 0
            float y = synth::sine(c.phase) * env * env * c.amp;
            c.phase += f / sr_;
            if (c.phase >= 1.0f) c.phase -= 1.0f;
            l += y * c.gl;
            r += y * c.gr;
            if (++c.age >= c.len) {
                c.on = false;
                // A short breath between notes; a longer rest after the
                // phrase's last note before this bird (or a new one) sings.
                float gap = b.notesLeft > 0 ? 0.03f + 0.12f * rng_.uniform() : 1.2f + 4.5f * rng_.uniform();
                b.wait = static_cast<uint32_t>(gap * sr_);
            }
            continue;
        }
        if (b.wait > 0) {
            b.wait--;
            continue;
        }
        if (b.notesLeft <= 0) {
            // New phrase from a new bird somewhere in the trees.
            b.notesLeft = 2 + static_cast<int>(rng_.uniform() * 5.0f);
            float lo = 2500.0f, span = 1500.0f;
            if (state_.region == Region::Pine) lo = 1700.0f, span = 900.0f;
            if (state_.region == Region::Cherry) lo = 3000.0f, span = 1200.0f;
            b.pitch = lo + span * rng_.uniform();
            b.pan = rng_.next() * 0.8f;
        }
        startBirdNote(b);
        b.notesLeft--;
    }
    return l;
}

float Ambience::crickets(float& r) {
    float l = 0.0f;
    for (Cricket& c : crickets_) {
        uint32_t chirpLen = c.pulses * c.pulseLen * 2;
        float y = 0.0f;
        if (c.pos < chirpLen) {
            uint32_t inPulse = c.pos % (c.pulseLen * 2);
            if (inPulse < c.pulseLen) {
                float x = static_cast<float>(inPulse) / static_cast<float>(c.pulseLen);
                float env = synth::sine(x * 0.5f);
                y = synth::sine(c.phase) * env * 0.09f;
            }
        }
        c.phase += c.freq / sr_;
        if (c.phase >= 1.0f) c.phase -= 1.0f;
        if (++c.pos >= c.period) c.pos = 0;
        float gl, gr;
        synth::panGains(c.pan, gl, gr);
        l += y * gl;
        r += y * gr;
    }
    return l;
}

void Ambience::rain(float& l, float& r) {
    float a = rainLpL_.lp(noiseL_.next());
    float b = rainLpR_.lp(noiseR_.next());
    a = rainHpL_.hp(a);
    b = rainHpR_.hp(b);
    l += a * 0.55f;
    r += b * 0.55f;
    // Individual drops on leaves and puddles.
    if (rng_.uniform() < 28.0f / sr_) {
        dropEnv_ = 0.25f + 0.35f * rng_.uniform();
        dropFreq_ = 1400.0f + 2400.0f * rng_.uniform();
        dropPan_ = rng_.next() * 0.9f;
        dropPhase_ = 0.0f;
    }
    if (dropEnv_ > 0.001f) {
        float y = synth::sine(dropPhase_) * dropEnv_ * 0.2f;
        dropPhase_ += dropFreq_ / sr_;
        dropFreq_ *= 1.00012f;
        dropEnv_ *= 0.9965f;
        float gl, gr;
        synth::panGains(dropPan_, gl, gr);
        l += y * gl;
        r += y * gr;
    }
}

void Ambience::wind(float& l, float& r) {
    if (windCtl_ == 0) {
        // Slow random walks steer the band-pass centres and the gusts.
        for (float& w : windWalk_) {
            w += rng_.next() * 0.06f;
            w *= 0.995f;
            if (w > 1.0f) w = 1.0f;
            if (w < -1.0f) w = -1.0f;
        }
        windGust_ += rng_.next() * 0.04f;
        windGust_ = windGust_ < 0.25f ? 0.25f : (windGust_ > 1.0f ? 1.0f : windGust_);
        windL_.set(380.0f + 260.0f * windWalk_[0], 0.28f, sr_);
        windR_.set(440.0f + 260.0f * windWalk_[1], 0.28f, sr_);
        windCtl_ = 256;
    }
    windCtl_--;
    l += windL_.bp(noiseL_.next()) * windGust_ * 0.5f;
    r += windR_.bp(noiseR_.next()) * windGust_ * 0.5f;
}

float Ambience::drips(float& r) {
    float y = 0.0f;
    if (dripWait_ == 0) {
        dripEnv_ = 0.5f + 0.5f * rng_.uniform();
        dripFreq_ = 650.0f + 650.0f * rng_.uniform();
        dripPhase_ = 0.0f;
        dripPan_ = rng_.next() * 0.8f;
        dripWait_ = static_cast<uint32_t>((0.6f + 2.4f * rng_.uniform()) * sr_);
    } else {
        dripWait_--;
    }
    if (dripEnv_ > 0.001f) {
        // The classic water-drop "plink": a sine whose pitch rises fast as
        // it decays.
        y = synth::sine(dripPhase_) * dripEnv_ * 0.28f;
        dripPhase_ += dripFreq_ / sr_;
        dripFreq_ *= 1.00011f;
        dripEnv_ *= 0.9978f;
    }
    float gl, gr;
    synth::panGains(dripPan_, gl, gr);
    // Short cave echo, mono feedback.
    float e = echo_[echoPos_];
    echo_[echoPos_] = y + e * 0.45f;
    if (++echoPos_ >= echoLen_) echoPos_ = 0;
    r += y * gr + e * 0.35f;
    return y * gl + e * 0.35f;
}

void Ambience::fire(float& l, float& r) {
    float rumble = fireLow_.lp(noiseL_.next()) * 0.6f;
    if (rng_.uniform() < 14.0f / sr_) {
        popEnv_ = 0.3f + 0.7f * rng_.uniform();
        popPan_ = rng_.next() * 0.5f;
    }
    float pop = 0.0f;
    if (popEnv_ > 0.002f) {
        pop = fireHp_.hp(noiseR_.next()) * popEnv_ * 0.5f;
        popEnv_ *= 0.93f;
    }
    float gl, gr;
    synth::panGains(popPan_, gl, gr);
    l += rumble + pop * gl;
    r += rumble + pop * gr;
}

void Ambience::render(float* lr, uint32_t frames) {
    const float muffleTarget = state_.indoors ? 0.15f : 1.0f;
    for (uint32_t k = 0; k < frames; k++) {
        float L = 0.0f, R = 0.0f;
        for (int i = 0; i < kAmbLayers; i++) {
            if (gain_[i] < target_[i]) {
                gain_[i] += slew_;
                if (gain_[i] > target_[i]) gain_[i] = target_[i];
            } else if (gain_[i] > target_[i]) {
                gain_[i] -= slew_;
                if (gain_[i] < target_[i]) gain_[i] = target_[i];
            }
            float g = gain_[i];
            if (g <= 0.0f) continue; // silent layers cost nothing
            float l = 0.0f, r = 0.0f;
            switch (static_cast<AmbLayer>(i)) {
            case AmbLayer::Birds: l = birds(r); break;
            case AmbLayer::Crickets: l = crickets(r); break;
            case AmbLayer::Rain: rain(l, r); break;
            case AmbLayer::Wind: wind(l, r); break;
            case AmbLayer::Drips: l = drips(r); break;
            case AmbLayer::Fire: fire(l, r); break;
            default: break;
            }
            L += l * g;
            R += r * g;
        }
        if (muffle_ != muffleTarget) {
            muffle_ += (muffleTarget > muffle_ ? 1.0f : -1.0f) * slew_;
            if ((muffleTarget > 0.5f && muffle_ > muffleTarget) || (muffleTarget < 0.5f && muffle_ < muffleTarget))
                muffle_ = muffleTarget;
        }
        float ml = muffleL_.lp(L), mr = muffleR_.lp(R);
        lr[2 * k] = L * muffle_ + ml * (1.0f - muffle_) * 0.8f;
        lr[2 * k + 1] = R * muffle_ + mr * (1.0f - muffle_) * 0.8f;
    }
}

} // namespace core
