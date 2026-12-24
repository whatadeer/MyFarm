// raylib backend for platform/audio.h: core::AudioEngine (mixer, sfx bank,
// procedural music and ambience), fed with the PCM16 @22050Hz clips from
// sfx/. The engine renders at 44100Hz (the mixer resamples the clips; music
// and ambience synthesise natively) and raylib's stream callback pulls its
// interleaved stereo output.
//
// Threading matches the engine's model (docs/audio-integration.md): on
// desktop/iOS miniaudio calls the callback on its own thread while the game
// thread only post*()s; on the web (no pthreads) the callback runs on the
// main thread between frames, so the SPSC queue is trivially safe.
//
// Browsers only allow audio after a user gesture; raylib's miniaudio backend
// resumes the context on the first tap/keypress, so the first moments may
// be silent - nothing to handle here.
#include "platform/audio.h"

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <new>
#include <string>
#include <vector>

#include <raylib.h>

#include "core/audio_engine.h"
#include "platform/log.h"
#include "platform_raylib/paths.h"

namespace platform {

namespace {

constexpr unsigned kRate = 44100;     // engine output
constexpr unsigned kClipRate = 22050; // the sfx/ clips
// ~23ms per callback: low effect latency without risking underruns.
constexpr unsigned kCallbackFrames = 1024;

bool gReady = false;
core::AudioEngine* gEngine = nullptr;
std::vector<int16_t> gClips[core::kSfxCount][core::kMaxVariants];

AudioStream gStream{};

// Last mood queued (the scenes re-send the same mood every second or so).
bool gMoodSent = false;
core::Mood gMood = core::Mood::Meadow;

// Likewise the last ambience state.
bool gAmbienceSent = false;
core::AmbienceState gAmbience;

void loadClips() {
    int loaded = 0;
    for (int i = 0; i < core::kSfxCount; i++) {
        const core::SfxDef& d = core::sfxDef(static_cast<core::SfxId>(i));
        for (int v = 0; v < d.variants; v++) {
            char rel[96];
            std::snprintf(rel, sizeof(rel), "sfx/%s_%d.pcm", d.name, v + 1);
            std::string path = rl::assetPath(rel);
            int size = 0;
            unsigned char* data = LoadFileData(path.c_str(), &size);
            if (!data || size < 2) {
                LOG("sfx missing: %s", path.c_str());
                if (data) UnloadFileData(data);
                continue;
            }
            std::vector<int16_t>& pcm = gClips[i][v];
            pcm.resize(static_cast<size_t>(size) / 2);
            const unsigned char* p = data;
            for (int16_t& s : pcm) { // little-endian PCM16, alignment-safe
                s = static_cast<int16_t>(p[0] | (p[1] << 8));
                p += 2;
            }
            UnloadFileData(data);
            core::audio::Clip c;
            c.samples = pcm.data();
            c.frames = static_cast<uint32_t>(pcm.size());
            c.sampleRate = kClipRate;
            gEngine->setClip(static_cast<core::SfxId>(i), v, c);
            loaded++;
        }
    }
    LOG("sfx: %d clips loaded", loaded);
}

void pull(void* buffer, unsigned int frames) {
    gEngine->render(static_cast<int16_t*>(buffer), frames);
}

void freeAll() {
    delete gEngine;
    gEngine = nullptr;
    for (auto& variants : gClips)
        for (auto& pcm : variants) std::vector<int16_t>().swap(pcm);
}

// Player volumes from Settings, on top of the engine's own mix.
float gMusicVol = 1.0f;
float gSfxVol = 1.0f;

void postLevel(core::audio::Bus bus, float vol) {
    if (gReady) gEngine->postBusVolume(bus, core::kBusLevel[static_cast<int>(bus)] * vol);
}

} // namespace

float musicVolume() { return gMusicVol; }
float sfxVolume() { return gSfxVol; }

void setMusicVolume(float v) {
    gMusicVol = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    postLevel(core::audio::Bus::Music, gMusicVol);
}

void setSfxVolume(float v) {
    gSfxVol = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    // Everything that isn't music.
    postLevel(core::audio::Bus::Sfx, gSfxVol);
    postLevel(core::audio::Bus::Ambience, gSfxVol);
    postLevel(core::audio::Bus::Ui, gSfxVol);
}

bool audioInit() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        LOG("audio device unavailable - playing silently");
        return false;
    }
    gEngine = new (std::nothrow) core::AudioEngine(kRate, static_cast<uint32_t>(std::time(nullptr)));
    if (!gEngine) {
        LOG("audio engine alloc failed - sound disabled");
        CloseAudioDevice();
        return false;
    }
    loadClips();
    SetAudioStreamBufferSizeDefault(static_cast<int>(kCallbackFrames));
    gStream = LoadAudioStream(kRate, 16, 2);
    SetAudioStreamCallback(gStream, pull);
    gReady = true;
    setMusicVolume(gMusicVol); // in case Settings were loaded first
    setSfxVolume(gSfxVol);
    PlayAudioStream(gStream);
    return true;
}

void audioShutdown() {
    if (!gReady) return;
    StopAudioStream(gStream);
    UnloadAudioStream(gStream); // after this the callback never runs again
    CloseAudioDevice();
    freeAll();
    gReady = false;
}

void playSfx(Sfx sfx) {
    if (gReady) gEngine->postSfx(sfx);
}

void playSfxAt(Sfx sfx, float dxTiles, float dyTiles) {
    if (gReady) gEngine->postSfxAt(sfx, dxTiles, dyTiles);
}

void setMusicMood(core::Mood mood) {
    // Only queue a command when the mood actually changes.
    if (!gReady || (gMoodSent && mood == gMood)) return;
    gMoodSent = true;
    gMood = mood;
    gEngine->postMood(mood);
}

void stopMusic() {
    if (!gReady) return;
    gMoodSent = false; // the next setMusicMood() restarts it
    gEngine->postStopMusic();
}

void updateMusic() {} // the stream callback pulls; nothing to pump

void setAmbience(const core::AmbienceState& state) {
    // Only queue a command when something changes.
    if (!gReady || (gAmbienceSent && state == gAmbience)) return;
    gAmbienceSent = true;
    gAmbience = state;
    gEngine->postAmbience(state);
}

void setBusVolume(core::audio::Bus bus, float volume) {
    if (gReady) gEngine->postBusVolume(bus, volume);
}

void setMasterVolume(float volume) {
    if (gReady) gEngine->postMasterVolume(volume);
}

} // namespace platform
