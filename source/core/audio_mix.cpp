#include "core/audio_mix.h"

#include <cmath>
#include <cstring>

namespace core {
namespace audio {

namespace {

constexpr uint32_t kBlock = 128;         // inner mix block (frames)
constexpr float kAntiClickSeconds = 0.003f;
constexpr float kDuckAttackSeconds = 0.04f;
constexpr float kDuckReleaseSeconds = 0.8f;
constexpr float kLimitThreshold = 0.89f; // ~ -1 dBFS
constexpr float kLimitReleaseSeconds = 0.12f;

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Equal-power pan law: centre is -3dB per side, so a sound panned across
// the stereo field keeps the same perceived loudness.
void panGains(float pan, float& l, float& r) {
    float a = (clampf(pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f; // 0..pi/2
    l = std::cos(a);
    r = std::sin(a);
}

} // namespace

float softClip(float x) {
    constexpr float t = 0.5f; // knee start
    float a = x < 0.0f ? -x : x;
    if (a <= t) return x;
    float u = a - t;
    float y = (u >= 2.0f * (1.0f - t)) ? 1.0f : t + u - u * u / (4.0f * (1.0f - t));
    return x < 0.0f ? -y : y;
}

Spatial spatialize(float dxTiles, float dyTiles) {
    Spatial s;
    float d = std::sqrt(dxTiles * dxTiles + dyTiles * dyTiles);
    if (d >= kFarTiles) {
        s.gain = 0.0f;
    } else if (d > kNearTiles) {
        // Inverse-square-ish rolloff, then a linear taper to exactly zero at
        // kFarTiles so there is no audible "pop" as a source crosses it.
        float x = (d - kNearTiles) / 4.0f;
        float inv = 1.0f / (1.0f + x * x);
        float taper = 1.0f - (d - kNearTiles) / (kFarTiles - kNearTiles);
        s.gain = inv * taper;
    }
    s.pan = clampf(dxTiles / 7.0f, -1.0f, 1.0f) * 0.8f;
    return s;
}

Mixer::Mixer(uint32_t sampleRate, int voiceCount)
    : sampleRate_(sampleRate ? sampleRate : 22050),
      voiceCount_(voiceCount < 1 ? 1 : (voiceCount > kMaxVoices ? kMaxVoices : voiceCount)) {}

float Mixer::loudness(const Voice& v) const {
    float pan = v.gainL > v.gainR ? v.gainL : v.gainR;
    return v.volume * v.fade * pan * busVolume_[static_cast<int>(v.bus)];
}

int Mixer::allocVoice(uint8_t priority) {
    for (int i = 0; i < voiceCount_; i++) {
        if (!voices_[i].active) return i;
    }
    int best = -1;
    for (int i = 0; i < voiceCount_; i++) {
        const Voice& v = voices_[i];
        if (v.priority > priority) continue; // never cut off something more important
        if (best < 0) {
            best = i;
            continue;
        }
        const Voice& b = voices_[best];
        if (v.priority != b.priority) {
            if (v.priority < b.priority) best = i;
            continue;
        }
        float lv = loudness(v), lb = loudness(b);
        // Treat loudness within ~0.5dB as a tie so "oldest" decides
        // between near-identical voices (e.g. a burst of footsteps).
        if (lv < lb * 0.94f) {
            best = i;
        } else if (lb < lv * 0.94f) {
            continue;
        } else if (v.startedAt < b.startedAt) {
            best = i;
        }
    }
    return best;
}

VoiceHandle Mixer::play(const Clip& clip, const PlayParams& p) {
    if (!clip.valid() || p.volume <= 0.0001f) return kNoVoice;
    int i = allocVoice(p.priority);
    if (i < 0) return kNoVoice;
    Voice& v = voices_[i];
    uint16_t gen = static_cast<uint16_t>(v.generation + 1);
    v = Voice{};
    v.generation = gen;
    v.active = true;
    v.clip = clip;
    float pitch = clampf(p.pitch, 0.25f, 4.0f);
    double step = static_cast<double>(pitch) * clip.sampleRate / sampleRate_;
    v.step = static_cast<uint32_t>(step * 65536.0 + 0.5);
    if (v.step == 0) v.step = 1;
    panGains(p.pan, v.gainL, v.gainR);
    v.volume = v.volumeTarget = p.volume;
    // Every start gets at least a tiny fade-in: a stolen voice's
    // replacement then never starts on a discontinuity.
    float fadeIn = p.fadeInSeconds > kAntiClickSeconds ? p.fadeInSeconds : kAntiClickSeconds;
    v.fade = 0.0f;
    v.fadeTarget = 1.0f;
    v.fadeStep = 1.0f / (fadeIn * sampleRate_);
    v.loop = p.loop;
    v.bus = p.bus;
    v.priority = p.priority;
    v.startedAt = clock_;
    return static_cast<VoiceHandle>((static_cast<int32_t>(gen) << 8) | i);
}

Mixer::Voice* Mixer::voiceFor(VoiceHandle h) {
    if (h < 0) return nullptr;
    int i = h & 0xFF;
    uint16_t gen = static_cast<uint16_t>(static_cast<uint32_t>(h) >> 8);
    if (i >= voiceCount_) return nullptr;
    Voice& v = voices_[i];
    return (v.active && v.generation == gen) ? &v : nullptr;
}

const Mixer::Voice* Mixer::voiceFor(VoiceHandle h) const {
    return const_cast<Mixer*>(this)->voiceFor(h);
}

bool Mixer::isPlaying(VoiceHandle h) const { return voiceFor(h) != nullptr; }

void Mixer::stop(VoiceHandle h, float fadeSeconds) {
    Voice* v = voiceFor(h);
    if (!v) return;
    float s = fadeSeconds > kAntiClickSeconds ? fadeSeconds : kAntiClickSeconds;
    v->fadeTarget = 0.0f;
    v->fadeStep = 1.0f / (s * sampleRate_);
    v->stopAtFadeEnd = true;
}

void Mixer::setVoiceVolume(VoiceHandle h, float volume, float rampSeconds) {
    Voice* v = voiceFor(h);
    if (!v) return;
    v->volumeTarget = volume < 0.0f ? 0.0f : volume;
    float s = rampSeconds > kAntiClickSeconds ? rampSeconds : kAntiClickSeconds;
    v->volumeStep = std::fabs(v->volumeTarget - v->volume) / (s * sampleRate_);
}

void Mixer::stopBus(Bus bus, float fadeSeconds) {
    for (int i = 0; i < voiceCount_; i++) {
        Voice& v = voices_[i];
        if (!v.active || v.bus != bus) continue;
        stop(static_cast<VoiceHandle>((static_cast<int32_t>(v.generation) << 8) | i), fadeSeconds);
    }
}

int Mixer::activeVoices() const {
    int n = 0;
    for (int i = 0; i < voiceCount_; i++) n += voices_[i].active ? 1 : 0;
    return n;
}

void Mixer::setBusVolume(Bus bus, float volume) { busVolume_[static_cast<int>(bus)] = clamp01(volume); }

void Mixer::fadeBus(Bus bus, float target, float seconds) {
    int b = static_cast<int>(bus);
    busFadeTarget_[b] = clamp01(target);
    if (seconds <= 0.0f) {
        busFade_[b] = busFadeTarget_[b];
        busFadeStep_[b] = 0.0f;
        return;
    }
    busFadeStep_[b] = 1.0f / (seconds * sampleRate_);
}

void Mixer::duck(Bus bus, float depth, float holdSeconds) {
    Duck& d = duck_[static_cast<int>(bus)];
    depth = clamp01(depth);
    if (d.holdRemaining == 0 || depth < d.depth) d.depth = depth;
    uint32_t hold = static_cast<uint32_t>((holdSeconds > 0.0f ? holdSeconds : 0.0f) * sampleRate_);
    if (hold > d.holdRemaining) d.holdRemaining = hold;
    if (d.holdRemaining == 0) d.holdRemaining = 1;
}

void Mixer::advanceDuck(Duck& d, uint32_t frames) {
    if (d.holdRemaining > 0) {
        float stepDown = static_cast<float>(frames) / (kDuckAttackSeconds * sampleRate_);
        d.gain -= stepDown;
        if (d.gain < d.depth) d.gain = d.depth;
        d.holdRemaining = d.holdRemaining > frames ? d.holdRemaining - frames : 0;
    } else if (d.gain < 1.0f) {
        d.gain += static_cast<float>(frames) / (kDuckReleaseSeconds * sampleRate_);
        if (d.gain > 1.0f) d.gain = 1.0f;
    }
}

void Mixer::mix(int16_t* out, uint32_t frames) {
    float acc[kBlock * 2];
    float src[kBlock * 2];
    float peak = 0.0f;
    const float limRelease = 1.0f - std::exp(-1.0f / (kLimitReleaseSeconds * sampleRate_));

    while (frames > 0) {
        uint32_t n = frames < kBlock ? frames : kBlock;
        std::memset(acc, 0, sizeof(float) * n * 2);

        // Per-bus gain for this block, ramped from last block's value so
        // volume/fade/duck changes are click-free.
        float g0[kBusCount], g1[kBusCount];
        for (int b = 0; b < kBusCount; b++) {
            // bus fade
            float f = busFade_[b], t = busFadeTarget_[b];
            if (f != t) {
                float delta = busFadeStep_[b] * n;
                f = (f < t) ? (f + delta > t ? t : f + delta) : (f - delta < t ? t : f - delta);
                busFade_[b] = f;
            }
            advanceDuck(duck_[b], n);
            g0[b] = busApplied_[b];
            g1[b] = busVolume_[b] * busFade_[b] * duck_[b].gain;
            busApplied_[b] = g1[b];
        }
        const float invN = 1.0f / static_cast<float>(n);

        // Streaming sources.
        for (int b = 0; b < kBusCount; b++) {
            StereoSource* s = sources_[b];
            if (!s) continue;
            if (g0[b] <= 0.0f && g1[b] <= 0.0f) {
                // Keep the source's clock running so it stays in step even
                // while muted (e.g. a music piece under a zero bus volume).
                s->render(src, n);
                continue;
            }
            s->render(src, n);
            float g = g0[b], dg = (g1[b] - g0[b]) * invN;
            for (uint32_t k = 0; k < n; k++) {
                acc[2 * k] += src[2 * k] * g;
                acc[2 * k + 1] += src[2 * k + 1] * g;
                g += dg;
            }
        }

        // Clip voices.
        for (int i = 0; i < voiceCount_; i++) {
            Voice& v = voices_[i];
            if (!v.active) continue;
            int b = static_cast<int>(v.bus);
            float g = g0[b], dg = (g1[b] - g0[b]) * invN;
            const int16_t* data = v.clip.samples;
            const uint64_t endFixed = static_cast<uint64_t>(v.clip.frames) << 16;
            for (uint32_t k = 0; k < n; k++) {
                if (v.pos >= endFixed) {
                    if (v.loop) {
                        v.pos -= endFixed;
                    } else {
                        v.active = false;
                        break;
                    }
                }
                uint32_t idx = static_cast<uint32_t>(v.pos >> 16);
                float frac = static_cast<float>(v.pos & 0xFFFF) * (1.0f / 65536.0f);
                float s0 = data[idx];
                float s1 = (idx + 1 < v.clip.frames) ? data[idx + 1] : (v.loop ? data[0] : 0.0f);
                float s = (s0 + (s1 - s0) * frac) * (1.0f / 32768.0f);

                if (v.fade != v.fadeTarget) {
                    if (v.fade < v.fadeTarget) {
                        v.fade += v.fadeStep;
                        if (v.fade > v.fadeTarget) v.fade = v.fadeTarget;
                    } else {
                        v.fade -= v.fadeStep;
                        if (v.fade <= v.fadeTarget) {
                            v.fade = v.fadeTarget;
                            if (v.stopAtFadeEnd && v.fade <= 0.0f) {
                                v.active = false;
                                break;
                            }
                        }
                    }
                }
                if (v.volume != v.volumeTarget) {
                    float span = v.volumeStep;
                    if (v.volume < v.volumeTarget) {
                        v.volume += span;
                        if (v.volume > v.volumeTarget) v.volume = v.volumeTarget;
                    } else {
                        v.volume -= span;
                        if (v.volume < v.volumeTarget) v.volume = v.volumeTarget;
                    }
                }
                float amp = s * v.volume * v.fade * g;
                acc[2 * k] += amp * v.gainL;
                acc[2 * k + 1] += amp * v.gainR;
                g += dg;
                v.pos += v.step;
            }
        }

        // Master gain + limiter: an instant-attack / smooth-release gain
        // computer that keeps peaks under kLimitThreshold, then softClip()
        // as a safety net. No hard clipping anywhere.
        for (uint32_t k = 0; k < n; k++) {
            float l = acc[2 * k] * master_;
            float r = acc[2 * k + 1] * master_;
            float a = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
            if (a > peak) peak = a;
            float want = a > kLimitThreshold ? kLimitThreshold / a : 1.0f;
            if (want < limGain_) {
                limGain_ = want;
            } else {
                limGain_ += (want - limGain_) * limRelease;
            }
            l = softClip(l * limGain_);
            r = softClip(r * limGain_);
            out[2 * k] = static_cast<int16_t>(std::lrintf(l * 32767.0f));
            out[2 * k + 1] = static_cast<int16_t>(std::lrintf(r * 32767.0f));
        }

        out += n * 2;
        frames -= n;
        clock_ += n;
    }
    lastPeak_ = peak;
}

} // namespace audio
} // namespace core
