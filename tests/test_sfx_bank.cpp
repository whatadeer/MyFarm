// Host-native tests for source/core/sfx_bank.h: the event table itself,
// that every clip it names was generated into sfx/, and the per-play
// behaviour (variant rotation, cooldown, instance cap, jingle ducking).
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "core/sfx_bank.h"
#include "minitest.h"

using namespace core;
using namespace core::audio;

static void test_table_is_well_formed() {
    std::set<std::string> names;
    for (int i = 0; i < kSfxCount; i++) {
        const SfxDef& d = sfxDef(static_cast<SfxId>(i));
        CHECK(d.name && d.name[0]);
        CHECK(names.insert(d.name).second); // unique
        CHECK(d.variants >= 1 && d.variants <= kMaxVariants);
        CHECK(d.volume > 0.0f && d.volume <= 1.0f);
        CHECK(d.pitchJitter >= 0.0f && d.pitchJitter < 0.2f);
        CHECK(d.maxInstances >= 1 && d.maxInstances <= 4);
    }
    // Every original event and every requested new one has at least two
    // variants except the jingles/one-off cues.
    CHECK(sfxDef(SfxId::Chop).variants >= 2);
    CHECK(sfxDef(SfxId::Mine).variants >= 2);
    CHECK(sfxDef(SfxId::StepGrass).variants >= 3);
    CHECK(sfxDef(SfxId::LevelUp).ducksMusic);
    // UI and jingles outrank footsteps in the voice pool.
    CHECK(sfxDef(SfxId::Ui).priority > sfxDef(SfxId::StepPath).priority);
    CHECK(sfxDef(SfxId::LevelUp).priority > sfxDef(SfxId::Chop).priority);
}

static void test_every_clip_exists() {
    int missing = 0;
    for (int i = 0; i < kSfxCount; i++) {
        const SfxDef& d = sfxDef(static_cast<SfxId>(i));
        for (int v = 1; v <= d.variants; v++) {
            char path[128];
            std::snprintf(path, sizeof(path), "../sfx/%s_%d.pcm", d.name, v);
            FILE* f = std::fopen(path, "rb");
            if (!f) {
                std::fprintf(stderr, "    missing %s (run tools/prep_audio.py)\n", path);
                missing++;
                continue;
            }
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            std::fclose(f);
            CHECK(size > 200 && size % 2 == 0);
            CHECK(size < 22050 * 2 * 4); // nothing over 4s
        }
    }
    CHECK(missing == 0);
}

namespace {
std::vector<int16_t> tone(uint32_t frames) {
    std::vector<int16_t> v(frames);
    for (uint32_t i = 0; i < frames; i++) v[i] = static_cast<int16_t>((i % 50 < 25) ? 8000 : -8000);
    return v;
}
Clip clip(const std::vector<int16_t>& v) {
    Clip c;
    c.samples = v.data();
    c.frames = static_cast<uint32_t>(v.size());
    return c;
}
} // namespace

static void test_variants_rotate_without_repeats() {
    Mixer m(22050, 24);
    SfxPlayer p(m, 3);
    std::vector<int16_t> clips[3] = {tone(500), tone(600), tone(700)};
    for (int v = 0; v < 3; v++) p.setClip(SfxId::Chop, v, clip(clips[v]));
    std::vector<int16_t> out(2 * 8192);
    std::set<int> seen;
    int prev = -1;
    for (int i = 0; i < 60; i++) {
        CHECK(p.play(SfxId::Chop) != kNoVoice);
        int v = p.lastVariant(SfxId::Chop);
        CHECK(v != prev);
        seen.insert(v);
        prev = v;
        m.mix(out.data(), 2205); // 100ms: past the 50ms cooldown
    }
    CHECK(seen.size() == 3);
}

static void test_cooldown_blocks_retrigger() {
    Mixer m(22050, 24);
    SfxPlayer p(m, 4);
    auto a = tone(4000);
    p.setClip(SfxId::Deny, 0, clip(a));
    p.setClip(SfxId::Deny, 1, clip(a));
    CHECK(p.play(SfxId::Deny) != kNoVoice);
    CHECK(p.play(SfxId::Deny) == kNoVoice); // 150ms cooldown
    std::vector<int16_t> out(2 * 8192);
    m.mix(out.data(), 22050 * 2 / 10 + 100);
    CHECK(p.play(SfxId::Deny) != kNoVoice);
}

static void test_instance_cap() {
    Mixer m(22050, 24);
    SfxPlayer p(m, 5);
    auto a = tone(22050);
    for (int v = 0; v < 4; v++) p.setClip(SfxId::StepPath, v, clip(a));
    std::vector<int16_t> out(2 * 8192);
    for (int i = 0; i < 6; i++) {
        p.play(SfxId::StepPath);
        m.mix(out.data(), 22050 * 15 / 100); // 150ms > 120ms cooldown
    }
    // Long clips, cap 2: never more than two footsteps (plus one fading).
    CHECK(m.activeVoices() <= 3);
    m.mix(out.data(), 2000);
    CHECK(m.activeVoices() <= 2);
}

static void test_jingle_ducks_music_and_far_is_silent() {
    Mixer m(22050, 24);
    SfxPlayer p(m, 6);
    auto a = tone(22050);
    p.setClip(SfxId::LevelUp, 0, clip(a));
    p.setClip(SfxId::LevelUp, 1, clip(a));
    CHECK(p.play(SfxId::LevelUp) != kNoVoice);
    std::vector<int16_t> out(2 * 8192);
    m.mix(out.data(), 2205);
    CHECK(m.duckGain(Bus::Music) < 0.5f);
    // A sound way off screen never takes a voice.
    p.setClip(SfxId::Moo, 0, clip(a));
    CHECK(p.play(SfxId::Moo, spatialize(30.0f, 0.0f)) == kNoVoice);
    CHECK(p.play(SfxId::Moo, spatialize(3.0f, 0.0f)) != kNoVoice);
}

static void test_missing_clips_are_harmless() {
    Mixer m(22050);
    SfxPlayer p(m, 7);
    CHECK(!p.hasClip(SfxId::Howl));
    CHECK(p.play(SfxId::Howl) == kNoVoice);
    CHECK(m.activeVoices() == 0);
}

int main() {
    printf("test_sfx_bank:\n");
    RUN(test_table_is_well_formed);
    RUN(test_every_clip_exists);
    RUN(test_variants_rotate_without_repeats);
    RUN(test_cooldown_blocks_retrigger);
    RUN(test_instance_cap);
    RUN(test_jingle_ducks_music_and_far_is_silent);
    RUN(test_missing_clips_are_harmless);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
