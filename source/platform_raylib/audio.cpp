// raylib backend for platform/audio.h: the same pre-trimmed mono PCM16
// @22050Hz clips the 3DS loads from romfs:/sfx, and the same procedural
// chiptune (core::generateBar + core::renderChunk) streamed through a
// raylib AudioStream instead of ndsp wave buffers.
//
// Browsers only allow audio after a user gesture; raylib's miniaudio backend
// resumes the context on the first tap/keypress, so the first few notes may
// be silent - nothing to handle here.
#include "platform/audio.h"

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <vector>

#include <raylib.h>

#include "core/chip_synth.h"
#include "platform/log.h"
#include "platform_raylib/paths.h"

namespace platform {

namespace {

// Index order MUST match the Sfx enum (same list as platform/audio.cpp).
const char* kSfxNames[static_cast<int>(Sfx::Count)] = {
    "till",  "dig", "chop", "mine", "demolish", "plant", "place", "harvest", "levelup", "deny", "ui",
    "bite",  "splash", "eat", "hurt", "hit", "kill", "bonk", "mail", "chime", "tame", "descend",
};

constexpr unsigned kSampleRate = 22050;
constexpr unsigned kMusicChunkSamples = 2048;
static_assert(kMusicChunkSamples <= core::kMaxChunkSamples, "chunk must fit chip_synth's scratch buffer");

bool gReady = false;
Sound gSounds[static_cast<int>(Sfx::Count)] = {};
bool gLoaded[static_cast<int>(Sfx::Count)] = {};

AudioStream gStream{};
bool gMusicPlaying = false;
core::Mood gMood = core::Mood::Calm;
core::Mood gPendingMood = core::Mood::Calm;
uint32_t gSeed = 0;
uint32_t gBarIndex = 0;
core::Bar gBar;
uint32_t gBarCursor = 0;
int16_t gChunk[kMusicChunkSamples];

// Same bar-boundary mood adoption as the 3DS streamer.
void fillMusicChunk(int16_t* dest, uint32_t count) {
    uint32_t written = 0;
    while (written < count) {
        if (gBarCursor >= gBar.totalSamples) {
            gMood = gPendingMood;
            gBar = core::generateBar(gMood, gSeed, gBarIndex++, kSampleRate);
            gBarCursor = 0;
        }
        uint32_t chunk = std::min(count - written, gBar.totalSamples - gBarCursor);
        core::renderChunk(gBar, gBarCursor, chunk, kSampleRate, dest + written);
        gBarCursor += chunk;
        written += chunk;
    }
}

float gMusicVol = 1.0f;
float gSfxVol = 1.0f;
constexpr float kMusicBase = 0.7f; // music sits under the effects at full volume

} // namespace

float musicVolume() { return gMusicVol; }
float sfxVolume() { return gSfxVol; }

void setMusicVolume(float v) {
    gMusicVol = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    if (gReady) SetAudioStreamVolume(gStream, kMusicBase * gMusicVol);
}

void setSfxVolume(float v) {
    gSfxVol = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

bool audioInit() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        LOG("audio device unavailable - playing silently");
        return false;
    }
    for (int i = 0; i < static_cast<int>(Sfx::Count); i++) {
        std::string path = rl::assetPath((std::string("sfx/") + kSfxNames[i] + ".pcm").c_str());
        int size = 0;
        unsigned char* data = LoadFileData(path.c_str(), &size);
        if (!data || size < 2) {
            LOG("sfx missing: %s", path.c_str());
            if (data) UnloadFileData(data);
            continue;
        }
        Wave w{};
        w.frameCount = static_cast<unsigned>(size / 2);
        w.sampleRate = kSampleRate;
        w.sampleSize = 16;
        w.channels = 1;
        w.data = data;
        gSounds[i] = LoadSoundFromWave(w);
        gLoaded[i] = true;
        UnloadFileData(data);
    }
    SetAudioStreamBufferSizeDefault(static_cast<int>(kMusicChunkSamples));
    gStream = LoadAudioStream(kSampleRate, 16, 1);
    gReady = true;
    return true;
}

void audioShutdown() {
    if (!gReady) return;
    for (int i = 0; i < static_cast<int>(Sfx::Count); i++)
        if (gLoaded[i]) UnloadSound(gSounds[i]);
    UnloadAudioStream(gStream);
    CloseAudioDevice();
    gReady = false;
}

void playSfx(Sfx sfx) {
    int i = static_cast<int>(sfx);
    if (!gReady || !gLoaded[i]) return;
    if (gSfxVol <= 0.0f) return;
    SetSoundVolume(gSounds[i], gSfxVol);
    PlaySound(gSounds[i]);
}

void setMusicMood(core::Mood mood) {
    if (!gReady) return;
    gPendingMood = mood;
    if (gMusicPlaying) return;
    gMood = mood;
    gSeed = static_cast<uint32_t>(std::time(nullptr)) ^ 0xA5A5A5A5u;
    gBarIndex = 0;
    gBar = core::generateBar(gMood, gSeed, gBarIndex++, kSampleRate);
    gBarCursor = 0;
    SetAudioStreamVolume(gStream, kMusicBase * gMusicVol);
    PlayAudioStream(gStream);
    gMusicPlaying = true;
}

void stopMusic() {
    if (!gMusicPlaying) return;
    StopAudioStream(gStream);
    gMusicPlaying = false;
}

void updateMusic() {
    if (!gMusicPlaying) return;
    while (IsAudioStreamProcessed(gStream)) {
        fillMusicChunk(gChunk, kMusicChunkSamples);
        UpdateAudioStream(gStream, gChunk, static_cast<int>(kMusicChunkSamples));
    }
}

} // namespace platform
