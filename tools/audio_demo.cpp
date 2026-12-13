// Renders a ~80 second listening demo of the audio engine to a WAV file:
// the real core::AudioEngine (same code the 3DS and raylib backends run)
// driven by a scripted little scene - a morning walk through the meadow,
// some farm work, a level-up, dusk and crickets, a rain front, a campfire,
// the Snowlands and the mine. One music piece plays and then rests, so the
// end of the demo is ambience only (the sparse-playback design).
//
//   make -C tests demo          (writes docs/audio-demo.wav)
//   tests/build/audio_demo <sfx-dir> <out.wav>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <vector>

#include "core/audio_engine.h"

using namespace core;

namespace {

constexpr uint32_t kRate = 22050;

std::vector<std::vector<int16_t>> gClips;

bool loadBank(AudioEngine& e, const char* dir) {
    int loaded = 0, missing = 0;
    for (int i = 0; i < kSfxCount; i++) {
        const SfxDef& d = sfxDef(static_cast<SfxId>(i));
        for (int v = 0; v < d.variants; v++) {
            char path[512];
            std::snprintf(path, sizeof(path), "%s/%s_%d.pcm", dir, d.name, v + 1);
            FILE* f = std::fopen(path, "rb");
            if (!f) {
                missing++;
                continue;
            }
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            std::vector<int16_t> pcm(static_cast<size_t>(size / 2));
            size_t got = std::fread(pcm.data(), 2, pcm.size(), f);
            std::fclose(f);
            pcm.resize(got);
            gClips.push_back(std::move(pcm));
            audio::Clip c;
            c.samples = gClips.back().data();
            c.frames = static_cast<uint32_t>(gClips.back().size());
            c.sampleRate = kRate;
            e.setClip(static_cast<SfxId>(i), v, c);
            loaded++;
        }
    }
    std::printf("loaded %d clips (%d missing)\n", loaded, missing);
    return loaded > 0;
}

void writeWav(const char* path, const std::vector<int16_t>& lr) {
    FILE* f = std::fopen(path, "wb");
    if (!f) {
        std::perror(path);
        return;
    }
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    uint32_t bytes = static_cast<uint32_t>(lr.size() * 2);
    std::fwrite("RIFF", 1, 4, f);
    u32(36 + bytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);
    u16(2);
    u32(kRate);
    u32(kRate * 4);
    u16(4);
    u16(16);
    std::fwrite("data", 1, 4, f);
    u32(bytes);
    std::fwrite(lr.data(), 2, lr.size(), f);
    std::fclose(f);
}

struct Cue {
    float at;
    std::function<void(AudioEngine&)> run;
};

} // namespace

int main(int argc, char** argv) {
    const char* sfxDir = argc > 1 ? argv[1] : "sfx";
    const char* outPath = argc > 2 ? argv[2] : "docs/audio-demo.wav";

    AudioEngine e(kRate, 20261206u);
    if (!loadBank(e, sfxDir)) {
        std::fprintf(stderr, "no clips in %s - run tools/prep_audio.py first\n", sfxDir);
        return 1;
    }

    AmbienceState amb; // meadow, morning
    std::vector<Cue> cues;
    auto at = [&](float t, std::function<void(AudioEngine&)> f) { cues.push_back({t, std::move(f)}); };
    auto sfx = [&](float t, SfxId id, float dx = 0.0f, float dy = 0.0f) {
        at(t, [=](AudioEngine& en) {
            if (dx == 0.0f && dy == 0.0f) {
                en.postSfx(id);
            } else {
                en.postSfxAt(id, dx, dy);
            }
        });
    };

    at(0.0f, [&](AudioEngine& en) { en.postAmbience(amb); });
    at(1.5f, [](AudioEngine& en) { en.postMood(Mood::Meadow); });

    // Morning walk on grass, then onto the path.
    for (int i = 0; i < 10; i++) sfx(2.0f + i * 0.34f, i < 6 ? SfxId::StepGrass : SfxId::StepPath, (i % 2) ? 0.3f : -0.3f);
    // Chop a tree just to the right; it falls.
    for (int i = 0; i < 5; i++) sfx(6.0f + i * 0.55f, i % 2 ? SfxId::Swing : SfxId::Chop, 1.0f);
    for (int i = 0; i < 5; i++) sfx(6.25f + i * 0.55f, SfxId::Chop, 1.0f);
    sfx(9.2f, SfxId::Harvest);
    // Farm work: till, plant, water.
    for (int i = 0; i < 3; i++) sfx(10.5f + i * 0.5f, SfxId::Till);
    for (int i = 0; i < 3; i++) sfx(12.2f + i * 0.45f, SfxId::Plant);
    sfx(14.0f, SfxId::WaterPour);
    // Animals around the farm (positional).
    sfx(15.5f, SfxId::Cluck, -4.0f, 1.0f);
    sfx(16.6f, SfxId::Moo, 6.0f, -2.0f);
    sfx(18.0f, SfxId::Cluck, -3.0f, 2.0f);
    sfx(18.8f, SfxId::Oink, 3.0f, 3.0f);
    // Into the house: door, the menu, out again.
    sfx(20.0f, SfxId::DoorOpen);
    at(20.6f, [&](AudioEngine& en) {
        AmbienceState in = amb;
        in.indoors = true;
        en.postAmbience(in);
    });
    for (int i = 0; i < 3; i++) sfx(21.0f + i * 0.25f, SfxId::StepWood);
    sfx(22.0f, SfxId::UiOpen);
    sfx(22.5f, SfxId::UiSelect);
    sfx(22.8f, SfxId::UiSelect);
    sfx(23.2f, SfxId::Ui);
    sfx(23.6f, SfxId::Place);
    sfx(24.1f, SfxId::Chime);
    sfx(24.8f, SfxId::UiClose);
    sfx(25.5f, SfxId::DoorClose);
    at(25.6f, [&](AudioEngine& en) { en.postAmbience(amb); });
    // Harvest a row, eat a snack, level up (the jingle ducks the music).
    for (int i = 0; i < 4; i++) sfx(27.0f + i * 0.4f, SfxId::Harvest);
    sfx(29.0f, SfxId::Eat);
    sfx(30.5f, SfxId::LevelUp);
    sfx(33.0f, SfxId::CastBloom);
    // Fishing at the pond.
    sfx(35.0f, SfxId::Swing);
    sfx(35.3f, SfxId::StepWater, 0.0f, 2.0f);
    sfx(37.0f, SfxId::Bite, 0.0f, 3.0f);
    sfx(38.0f, SfxId::Splash, 0.0f, 3.0f);
    sfx(38.6f, SfxId::Tame);
    // Dusk: birds give way to crickets over ~12s.
    for (int k = 0; k <= 12; k++) {
        at(40.0f + k, [&, k](AudioEngine& en) {
            AmbienceState s = amb;
            s.darkness = static_cast<float>(k) / 12.0f;
            en.postAmbience(s);
        });
    }
    sfx(47.0f, SfxId::Yip, -9.0f, -4.0f);
    sfx(50.0f, SfxId::Howl, 10.0f, -6.0f);
    // A rain front rolls in (music has finished: the gap is ambience only).
    at(56.0f, [&](AudioEngine& en) {
        AmbienceState s = amb;
        s.darkness = 1.0f;
        s.raining = true;
        en.postAmbience(s);
    });
    // Shelter by a campfire.
    at(62.0f, [&](AudioEngine& en) {
        AmbienceState s = amb;
        s.darkness = 1.0f;
        s.raining = true;
        s.fireDistance = 1.5f;
        en.postAmbience(s);
    });
    sfx(64.0f, SfxId::CastEmber);
    // North into the Snowlands.
    at(67.0f, [&](AudioEngine& en) {
        AmbienceState s;
        s.region = Region::Snow;
        s.darkness = 0.3f;
        s.raining = true;
        en.postAmbience(s);
    });
    for (int i = 0; i < 8; i++) sfx(67.5f + i * 0.38f, SfxId::StepSnow, (i % 2) ? 0.3f : -0.3f);
    sfx(71.0f, SfxId::CastFrost);
    // Down the mineshaft.
    sfx(73.0f, SfxId::Descend);
    at(73.5f, [&](AudioEngine& en) {
        AmbienceState s;
        s.inMine = true;
        en.postAmbience(s);
    });
    for (int i = 0; i < 4; i++) sfx(75.0f + i * 0.6f, SfxId::Mine, -1.0f);
    sfx(77.6f, SfxId::Bonk, -1.0f);
    sfx(78.5f, SfxId::Hit, 1.0f);
    sfx(79.0f, SfxId::Hurt);
    sfx(79.6f, SfxId::Hit, 1.0f);
    sfx(80.0f, SfxId::Kill, 1.0f);
    sfx(81.0f, SfxId::CastHollow);

    const float total = 84.0f;
    std::vector<int16_t> out(static_cast<size_t>(total * kRate) * 2);
    size_t cue = 0;
    std::sort(cues.begin(), cues.end(), [](const Cue& a, const Cue& b) { return a.at < b.at; });
    const uint32_t block = 256;
    for (uint32_t pos = 0; pos < total * kRate; pos += block) {
        float now = static_cast<float>(pos) / kRate;
        while (cue < cues.size() && cues[cue].at <= now) cues[cue++].run(e);
        uint32_t n = std::min<uint32_t>(block, static_cast<uint32_t>(total * kRate) - pos);
        e.render(out.data() + 2 * pos, n);
    }
    // Fade the last second.
    size_t frames = out.size() / 2;
    for (size_t i = frames - kRate; i < frames; i++) {
        float g = static_cast<float>(frames - i) / kRate;
        out[2 * i] = static_cast<int16_t>(out[2 * i] * g);
        out[2 * i + 1] = static_cast<int16_t>(out[2 * i + 1] * g);
    }
    writeWav(outPath, out);
    std::printf("wrote %s (%.0fs, music piece %.0fs then %s)\n", outPath, total,
                static_cast<float>(e.music().currentPlayer().song().totalSamples) / kRate,
                e.music().state() == MusicDirector::State::Gap ? "resting" : "playing");
    return 0;
}
