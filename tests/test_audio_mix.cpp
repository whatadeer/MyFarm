// Host-native tests for source/core/audio_mix.h (mixer, voice stealing,
// buses, ducking, limiter, spatialisation) and core/audio_engine.h (the
// command queue in front of it).
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "core/audio_engine.h"
#include "core/audio_mix.h"
#include "minitest.h"

using namespace core;
using namespace core::audio;

namespace {

std::vector<int16_t> sineClip(float hz, uint32_t frames, float amp = 0.5f, uint32_t sr = 22050) {
    std::vector<int16_t> v(frames);
    for (uint32_t i = 0; i < frames; i++)
        v[i] = static_cast<int16_t>(std::sin(6.2831853f * hz * i / sr) * amp * 32767.0f);
    return v;
}

Clip clipOf(const std::vector<int16_t>& v, uint32_t sr = 22050) {
    Clip c;
    c.samples = v.data();
    c.frames = static_cast<uint32_t>(v.size());
    c.sampleRate = sr;
    return c;
}

struct Energy {
    double l = 0, r = 0;
};

Energy mixEnergy(Mixer& m, uint32_t frames) {
    std::vector<int16_t> out(frames * 2);
    m.mix(out.data(), frames);
    Energy e;
    for (uint32_t i = 0; i < frames; i++) {
        e.l += std::fabs(static_cast<double>(out[2 * i]));
        e.r += std::fabs(static_cast<double>(out[2 * i + 1]));
    }
    return e;
}

class ConstSource : public StereoSource {
public:
    float value = 0.5f;
    void render(float* lr, uint32_t frames) override {
        for (uint32_t i = 0; i < 2 * frames; i++) lr[i] = value;
    }
};

} // namespace

static void test_spatialize_falloff_and_pan() {
    Spatial here = spatialize(0, 0);
    CHECK(here.gain == 1.0f);
    CHECK(here.pan == 0.0f);
    CHECK(spatialize(1, 1).gain == 1.0f); // within kNearTiles
    CHECK(spatialize(kFarTiles, 0).gain == 0.0f);
    CHECK(spatialize(30, 30).gain == 0.0f);
    float prev = 1.0f;
    for (float d = 0.0f; d < kFarTiles; d += 0.5f) {
        float g = spatialize(d, 0).gain;
        CHECK(g <= prev + 1e-6f); // never gets louder with distance
        CHECK(g >= 0.0f);
        prev = g;
    }
    CHECK(spatialize(6, 0).gain < 0.5f);
    CHECK(spatialize(6, 0).gain > 0.05f);
    CHECK(spatialize(5, 0).pan > 0.3f);
    CHECK(spatialize(-5, 0).pan < -0.3f);
    CHECK(std::fabs(spatialize(0, 8).pan) < 1e-6f); // straight below: centred
    CHECK(spatialize(100, 0).pan <= 0.8f);          // never fully hard
}

static void test_soft_clip_shape() {
    CHECK(softClip(0.0f) == 0.0f);
    CHECK(std::fabs(softClip(0.3f) - 0.3f) < 1e-6f);
    CHECK(softClip(5.0f) == 1.0f);
    CHECK(softClip(-5.0f) == -1.0f);
    float prev = -2.0f;
    for (float x = -3.0f; x <= 3.0f; x += 0.01f) {
        float y = softClip(x);
        CHECK(y >= prev - 1e-6f); // monotonic
        CHECK(y <= 1.0f && y >= -1.0f);
        prev = y;
    }
    // Continuous through the knee: no step at 0.5 or 1.5.
    CHECK(std::fabs(softClip(0.5001f) - softClip(0.4999f)) < 1e-3f);
    CHECK(std::fabs(softClip(1.5001f) - softClip(1.4999f)) < 1e-3f);
}

static void test_voice_pool_size() {
    Mixer m(22050);
    CHECK(m.voiceCount() >= 16);
    auto a = sineClip(440, 22050);
    for (int i = 0; i < m.voiceCount(); i++) {
        PlayParams p;
        CHECK(m.play(clipOf(a), p) != kNoVoice);
    }
    CHECK(m.activeVoices() == m.voiceCount());
}

static void test_steal_never_takes_higher_priority() {
    Mixer m(22050, 16);
    auto a = sineClip(440, 22050);
    PlayParams hi;
    hi.priority = 200;
    std::vector<VoiceHandle> hs;
    for (int i = 0; i < 16; i++) hs.push_back(m.play(clipOf(a), hi));
    PlayParams lo;
    lo.priority = 100;
    CHECK(m.play(clipOf(a), lo) == kNoVoice);
    for (VoiceHandle h : hs) CHECK(m.isPlaying(h));
    // Equal priority may steal.
    CHECK(m.play(clipOf(a), hi) != kNoVoice);
}

static void test_steal_lowest_priority_first() {
    Mixer m(22050, 16);
    auto a = sineClip(440, 22050);
    std::vector<VoiceHandle> hs;
    for (int i = 0; i < 16; i++) {
        PlayParams p;
        p.priority = static_cast<uint8_t>(i == 7 ? 10 : 90);
        p.volume = (i == 7) ? 1.0f : 0.2f; // the low-priority one is the LOUDEST
        hs.push_back(m.play(clipOf(a), p));
    }
    PlayParams p;
    p.priority = 100;
    CHECK(m.play(clipOf(a), p) != kNoVoice);
    CHECK(!m.isPlaying(hs[7]));
    for (int i = 0; i < 16; i++)
        if (i != 7) CHECK(m.isPlaying(hs[i]));
}

static void test_steal_quietest_then_oldest() {
    Mixer m(22050, 16);
    auto a = sineClip(440, 22050 * 2);
    std::vector<VoiceHandle> hs;
    int16_t scratch[2 * 64];
    for (int i = 0; i < 16; i++) {
        PlayParams p;
        p.priority = 50;
        p.volume = (i == 11) ? 0.1f : 0.8f;
        hs.push_back(m.play(clipOf(a), p));
        m.mix(scratch, 64); // voices start at different times
    }
    PlayParams p;
    p.priority = 50;
    VoiceHandle n1 = m.play(clipOf(a), p);
    CHECK(n1 != kNoVoice);
    CHECK(!m.isPlaying(hs[11])); // the quietest went first
    m.mix(scratch, 64);
    // Everyone left is equally loud: the oldest (#0) goes next.
    VoiceHandle n2 = m.play(clipOf(a), p);
    CHECK(n2 != kNoVoice);
    CHECK(!m.isPlaying(hs[0]));
    CHECK(m.isPlaying(hs[1]));
    CHECK(m.isPlaying(n1));
}

static void test_stale_handle_is_ignored() {
    Mixer m(22050, 1);
    auto a = sineClip(440, 1000);
    VoiceHandle h1 = m.play(clipOf(a), PlayParams{});
    VoiceHandle h2 = m.play(clipOf(a), PlayParams{}); // steals the only voice
    CHECK(h1 != h2);
    CHECK(!m.isPlaying(h1));
    m.stop(h1); // must not stop h2
    int16_t buf[2 * 32];
    m.mix(buf, 32);
    CHECK(m.isPlaying(h2));
}

static void test_clip_ends_and_pitch_scales_length() {
    Mixer m(22050);
    auto a = sineClip(440, 2000);
    VoiceHandle h1 = m.play(clipOf(a), PlayParams{});
    PlayParams fast;
    fast.pitch = 2.0f;
    VoiceHandle h2 = m.play(clipOf(a), fast);
    std::vector<int16_t> out(2 * 1100);
    m.mix(out.data(), 1100);
    CHECK(m.isPlaying(h1));
    CHECK(!m.isPlaying(h2)); // 2000 frames at 2x = 1000 output frames
    m.mix(out.data(), 1000);
    CHECK(!m.isPlaying(h1));
    CHECK(m.activeVoices() == 0);
}

static void test_loop_keeps_playing_until_stopped() {
    Mixer m(22050);
    auto a = sineClip(440, 500);
    PlayParams p;
    p.loop = true;
    VoiceHandle h = m.play(clipOf(a), p);
    std::vector<int16_t> out(2 * 4000);
    m.mix(out.data(), 4000);
    CHECK(m.isPlaying(h));
    m.stop(h, 0.05f);
    m.mix(out.data(), 1000);
    CHECK(m.isPlaying(h)); // still fading (50ms = 1102 frames)
    m.mix(out.data(), 400);
    CHECK(!m.isPlaying(h));
}

static void test_pan_places_sound() {
    auto a = sineClip(440, 22050);
    Mixer right(22050);
    PlayParams p;
    p.pan = 0.9f;
    right.play(clipOf(a), p);
    Energy er = mixEnergy(right, 4000);
    CHECK(er.r > er.l * 4.0);
    Mixer left(22050);
    p.pan = -0.9f;
    left.play(clipOf(a), p);
    Energy el = mixEnergy(left, 4000);
    CHECK(el.l > el.r * 4.0);
    Mixer centre(22050);
    p.pan = 0.0f;
    centre.play(clipOf(a), p);
    Energy ec = mixEnergy(centre, 4000);
    CHECK(std::fabs(ec.l - ec.r) < ec.l * 0.01);
}

static void test_bus_volume_and_master() {
    auto a = sineClip(440, 22050);
    Mixer m(22050);
    m.play(clipOf(a), PlayParams{});
    mixEnergy(m, 256);
    Energy full = mixEnergy(m, 2000);
    m.setBusVolume(Bus::Sfx, 0.5f);
    mixEnergy(m, 256); // ramp
    Energy half = mixEnergy(m, 2000);
    CHECK(std::fabs(half.l / full.l - 0.5) < 0.05);
    // Other buses are untouched.
    CHECK(m.busVolume(Bus::Ui) == 1.0f);
    m.setBusVolume(Bus::Sfx, 0.0f);
    mixEnergy(m, 256);
    Energy none = mixEnergy(m, 2000);
    CHECK(none.l == 0.0 && none.r == 0.0);
    m.setBusVolume(Bus::Sfx, 1.0f);
    m.setMasterVolume(0.25f);
    mixEnergy(m, 256);
    Energy quarter = mixEnergy(m, 2000);
    CHECK(std::fabs(quarter.l / full.l - 0.25) < 0.05);
}

static void test_ducking_dips_and_recovers() {
    Mixer m(22050);
    ConstSource music;
    music.value = 0.3f;
    m.setSource(Bus::Music, &music);
    std::vector<int16_t> out(2 * 22050);
    m.mix(out.data(), 1000);
    int16_t before = out[2 * 999];
    m.duck(Bus::Music, 0.3f, 0.5f);
    m.mix(out.data(), 4410); // 200ms: well past the 40ms attack
    int16_t ducked = out[2 * 4409];
    CHECK(std::abs(ducked - static_cast<int>(before * 0.3f)) < 200);
    CHECK(m.duckGain(Bus::Music) < 0.35f);
    m.mix(out.data(), 22050 * 2 / 2); // hold ends, then 0.8s release
    m.mix(out.data(), 22050);
    CHECK(m.duckGain(Bus::Music) == 1.0f);
    CHECK(std::abs(out[2 * 22049] - before) < 5);
}

static void test_bus_fade() {
    Mixer m(22050);
    ConstSource amb;
    m.setSource(Bus::Ambience, &amb);
    m.fadeBus(Bus::Ambience, 0.0f, 1.0f);
    std::vector<int16_t> out(2 * 11025);
    m.mix(out.data(), 11025);
    CHECK(m.busFade(Bus::Ambience) > 0.45f && m.busFade(Bus::Ambience) < 0.55f);
    m.mix(out.data(), 11025);
    m.mix(out.data(), 256);
    CHECK(m.busFade(Bus::Ambience) == 0.0f);
    CHECK(out[2 * 255] == 0);
}

static void test_limiter_never_hard_clips() {
    Mixer m(22050, 24);
    // 24 full-scale voices in phase: ~24x over full scale before limiting.
    std::vector<int16_t> sq(22050);
    for (size_t i = 0; i < sq.size(); i++) sq[i] = ((i / 25) % 2) ? 32767 : -32767;
    for (int i = 0; i < 24; i++) m.play(clipOf(sq), PlayParams{});
    std::vector<int16_t> out(2 * 8000);
    m.mix(out.data(), 8000);
    CHECK(m.lastPrelimitPeak() > 10.0f);
    int maxAbs = 0;
    for (int16_t s : out) maxAbs = std::max(maxAbs, std::abs(static_cast<int>(s)));
    CHECK(maxAbs < 32767);       // never pinned at the rail
    CHECK(maxAbs > 20000);       // but still loud
    // A quiet signal passes through essentially unchanged.
    Mixer q(22050);
    auto s = sineClip(440, 22050, 0.2f);
    q.play(clipOf(s), PlayParams{});
    std::vector<int16_t> o2(2 * 2000);
    q.mix(o2.data(), 2000);
    int peak = 0;
    for (int16_t v : o2) peak = std::max(peak, std::abs(static_cast<int>(v)));
    // 0.2 FS sine, centre pan (-3dB): ~0.141 FS.
    CHECK(std::abs(peak - static_cast<int>(0.2f * 0.7071f * 32767)) < 300);
}

static void test_spsc_queue() {
    SpscQueue<int, 4> q;
    int v = 0;
    CHECK(!q.pop(v));
    CHECK(q.push(1) && q.push(2) && q.push(3) && q.push(4));
    CHECK(!q.push(5)); // full
    CHECK(q.pop(v) && v == 1);
    CHECK(q.push(5));
    for (int want : {2, 3, 4, 5}) CHECK(q.pop(v) && v == want);
    CHECK(!q.pop(v));
}

static void test_engine_commands_apply_on_render() {
    AudioEngine e(22050, 1234);
    auto a = sineClip(660, 4000, 0.6f);
    e.setClip(SfxId::Chop, 0, clipOf(a));
    e.postBusVolume(Bus::Music, 0.0f);
    e.postBusVolume(Bus::Ambience, 0.0f);
    e.postSfx(SfxId::Chop);
    CHECK(e.mixer().activeVoices() == 0); // nothing happens until render()
    std::vector<int16_t> out(2 * 1024);
    e.render(out.data(), 1024);
    CHECK(e.mixer().activeVoices() == 1);
    bool loud = false;
    for (int16_t s : out) loud = loud || std::abs(s) > 1000;
    CHECK(loud);
    // Positional: far away is silent (no voice at all).
    e.postSfxAt(SfxId::Chop, 40.0f, 0.0f);
    e.render(out.data(), 64);
    CHECK(e.mixer().activeVoices() <= 1);
    // A flood of commands is dropped, not blocking.
    for (int i = 0; i < 200; i++) e.postMood(Mood::Meadow);
    CHECK(e.droppedCommands() > 0);
    e.render(out.data(), 64);
}

int main() {
    printf("test_audio_mix\n");
    RUN(test_spatialize_falloff_and_pan);
    RUN(test_soft_clip_shape);
    RUN(test_voice_pool_size);
    RUN(test_steal_never_takes_higher_priority);
    RUN(test_steal_lowest_priority_first);
    RUN(test_steal_quietest_then_oldest);
    RUN(test_stale_handle_is_ignored);
    RUN(test_clip_ends_and_pitch_scales_length);
    RUN(test_loop_keeps_playing_until_stopped);
    RUN(test_pan_places_sound);
    RUN(test_bus_volume_and_master);
    RUN(test_ducking_dips_and_recovers);
    RUN(test_bus_fade);
    RUN(test_limiter_never_hard_clips);
    RUN(test_spsc_queue);
    RUN(test_engine_commands_apply_on_render);
    printf("  %d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
