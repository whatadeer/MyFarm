#pragma once

#include <atomic>
#include <cstdint>

// Host-testable software mixer. Every sound the game makes - one-shot
// clips, the procedural music and the procedural ambience - is summed here
// into one interleaved stereo PCM16 stream, so a platform backend (ndsp on
// 3DS, a raylib AudioStream on web/iOS) only has to ship finished buffers
// to the hardware. Nothing in this file touches a platform API.
//
// Signal flow:
//
//   clip voices --(voice vol, fade, pan)--+
//                                         +--> bus gain (user volume x bus
//   StereoSource per bus (music, amb.) ---+     fade x duck) --> master -->
//                                               soft limiter --> int16 LR
//
// Threading: a Mixer is NOT thread-safe. One thread (the audio thread)
// owns it; other threads talk to it through audio_engine.h's command queue.
namespace core {
namespace audio {

enum class Bus : uint8_t { Music = 0, Sfx = 1, Ambience = 2, Ui = 3, Count = 4 };
constexpr int kBusCount = static_cast<int>(Bus::Count);

// A mono PCM16 clip. The mixer only borrows the samples: whoever loaded
// them keeps them alive for as long as any voice might play them.
struct Clip {
    const int16_t* samples = nullptr;
    uint32_t frames = 0;
    uint32_t sampleRate = 22050;
    bool valid() const { return samples && frames > 0; }
};

// A streaming producer mixed into one bus (the music director, the
// ambience bed). render() OVERWRITES `lr` with `frames` interleaved stereo
// float frames, nominally in [-1, 1].
class StereoSource {
public:
    virtual ~StereoSource() = default;
    virtual void render(float* lr, uint32_t frames) = 0;
};

// Where a sound sits relative to the listener (the player).
struct Spatial {
    float gain = 1.0f; // 0..1 distance attenuation
    float pan = 0.0f;  // -1 hard left .. +1 hard right
};

// Distance falloff + pan from a tile offset (source minus player, in
// tiles; +x is right, +y is down). Full volume within kNearTiles, then an
// inverse-square-ish rolloff that reaches exactly 0 at kFarTiles, so
// something off the edge of the 3DS top screen (~12 tiles across) is a
// faint hint rather than a full-volume surprise. Pan follows dx only and
// never goes fully hard, so nothing ever vanishes from one ear.
constexpr float kNearTiles = 1.5f;
constexpr float kFarTiles = 16.0f;
Spatial spatialize(float dxTiles, float dyTiles);

struct PlayParams {
    Bus bus = Bus::Sfx;
    float volume = 1.0f; // linear, pre-bus
    float pitch = 1.0f;  // playback-rate multiplier (0.25 .. 4)
    float pan = 0.0f;    // -1 .. +1, equal-power
    uint8_t priority = 64; // higher wins a voice when the pool is full
    bool loop = false;
    float fadeInSeconds = 0.0f;
};

// Voice handles carry a generation counter so a stale handle (its voice
// has since been stolen or ended and reused) is safely ignored.
using VoiceHandle = int32_t;
constexpr VoiceHandle kNoVoice = -1;

class Mixer {
public:
    static constexpr int kMaxVoices = 32;
    static constexpr int kDefaultVoices = 20;

    explicit Mixer(uint32_t sampleRate = 22050, int voiceCount = kDefaultVoices);

    uint32_t sampleRate() const { return sampleRate_; }
    int voiceCount() const { return voiceCount_; }

    // Starts a clip. When every voice is busy, steals one per the policy
    // below; returns kNoVoice if the clip is invalid, inaudible, or every
    // voice is busy with something more important.
    //
    // Stealing policy: only voices with priority <= the newcomer's are
    // candidates (a higher-priority voice is never cut off mid-play).
    // Among candidates the lowest priority goes first, then the quietest
    // (current effective loudness: volume x fade x bus x pan peak), then
    // the oldest.
    VoiceHandle play(const Clip& clip, const PlayParams& params);

    bool isPlaying(VoiceHandle h) const;
    // fadeSeconds == 0 cuts after a 3ms anti-click ramp.
    void stop(VoiceHandle h, float fadeSeconds = 0.0f);
    void setVoiceVolume(VoiceHandle h, float volume, float rampSeconds = 0.05f);
    void stopBus(Bus bus, float fadeSeconds);
    int activeVoices() const;

    // User-facing volume per bus and overall (0..1). Changes are ramped
    // over one mix block, so a slider drag never zippers.
    void setBusVolume(Bus bus, float volume);
    float busVolume(Bus bus) const { return busVolume_[static_cast<int>(bus)]; }
    void setMasterVolume(float volume) { master_ = clamp01(volume); }
    float masterVolume() const { return master_; }

    // Bus fades (music crossfades, ambience in/out on scene change):
    // linear ramp of the bus's fade gain to `target` over `seconds`.
    void fadeBus(Bus bus, float target, float seconds);
    float busFade(Bus bus) const { return busFade_[static_cast<int>(bus)]; }

    // Ducks `bus` (normally Music, under a jingle) to `depth` (0..1) with a
    // 40ms attack, holds for `holdSeconds`, then releases over 0.8s. A new
    // duck while one is active extends the hold and keeps the deeper depth.
    void duck(Bus bus, float depth, float holdSeconds);
    float duckGain(Bus bus) const { return duck_[static_cast<int>(bus)].gain; }

    // Streaming producers (not owned). nullptr detaches.
    void setSource(Bus bus, StereoSource* source) { sources_[static_cast<int>(bus)] = source; }

    // Mixes `frames` interleaved stereo frames into `out` (2*frames int16).
    void mix(int16_t* out, uint32_t frames);

    // Samples mixed since construction - the mixer's clock.
    uint64_t now() const { return clock_; }

    // Exposed for tests: peak |sample| of the last mix() before limiting.
    float lastPrelimitPeak() const { return lastPeak_; }

    static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

private:
    struct Voice {
        bool active = false;
        uint16_t generation = 0;
        Clip clip;
        uint64_t pos = 0;  // 48.16 fixed-point read position in clip frames
        uint32_t step = 0; // 16.16 fixed-point increment per output frame
        float gainL = 0.0f, gainR = 0.0f;
        float volume = 1.0f, volumeTarget = 1.0f, volumeStep = 0.0f;
        float fade = 1.0f, fadeTarget = 1.0f, fadeStep = 0.0f;
        bool stopAtFadeEnd = false;
        bool loop = false;
        Bus bus = Bus::Sfx;
        uint8_t priority = 0;
        uint64_t startedAt = 0;
    };
    struct Duck {
        float gain = 1.0f;
        float depth = 1.0f;
        uint32_t holdRemaining = 0;
    };

    int allocVoice(uint8_t priority);
    float loudness(const Voice& v) const;
    Voice* voiceFor(VoiceHandle h);
    const Voice* voiceFor(VoiceHandle h) const;
    void advanceDuck(Duck& d, uint32_t frames);

    uint32_t sampleRate_;
    int voiceCount_;
    Voice voices_[kMaxVoices];
    StereoSource* sources_[kBusCount] = {};
    float busVolume_[kBusCount] = {1.0f, 1.0f, 1.0f, 1.0f};
    float busApplied_[kBusCount] = {1.0f, 1.0f, 1.0f, 1.0f}; // last block's effective gain
    float busFade_[kBusCount] = {1.0f, 1.0f, 1.0f, 1.0f};
    float busFadeTarget_[kBusCount] = {1.0f, 1.0f, 1.0f, 1.0f};
    float busFadeStep_[kBusCount] = {0.0f, 0.0f, 0.0f, 0.0f};
    Duck duck_[kBusCount];
    float master_ = 1.0f;
    float limGain_ = 1.0f;
    float lastPeak_ = 0.0f;
    uint64_t clock_ = 0;
};

// Soft limiter primitives, exposed for tests. softClip() is identity-ish
// for small signals, monotonic, and saturates smoothly at +-1 (quadratic
// knee from |x| = 0.5 to 1.5) instead of the flat-topped square a hard clip
// makes.
float softClip(float x);

// Single-producer / single-consumer ring of POD messages: the main thread
// posts, the audio thread drains. Lock-free (one atomic index each side),
// so posting never blocks behind a mix in progress.
template <typename T, uint32_t N>
class SpscQueue {
    static_assert((N & (N - 1)) == 0, "capacity must be a power of two");

public:
    bool push(const T& item) {
        uint32_t head = head_.load(std::memory_order_relaxed);
        uint32_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail >= N) return false; // full: drop rather than block
        items_[head & (N - 1)] = item;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& out) {
        uint32_t tail = tail_.load(std::memory_order_relaxed);
        uint32_t head = head_.load(std::memory_order_acquire);
        if (tail == head) return false;
        out = items_[tail & (N - 1)];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    T items_[N];
    std::atomic<uint32_t> head_{0};
    std::atomic<uint32_t> tail_{0};
};

} // namespace audio
} // namespace core
