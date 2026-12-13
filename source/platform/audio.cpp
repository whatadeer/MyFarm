#include "platform/audio.h"

#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

#include <3ds.h>

#include "core/audio_engine.h"
#include "platform/log.h"

namespace platform {

namespace {

// The engine renders 22050Hz interleaved stereo PCM16 into a ring of ndsp
// wave buffers on one channel. A dedicated thread refills each buffer as
// ndsp finishes it (woken by ndsp's per-frame callback), so a slow game
// frame never starves the DSP: kBufferCount x kChunkFrames is ~139ms of
// queued audio, while a new sound effect waits at most one chunk (~23ms)
// plus the queue ahead of it.
constexpr uint32_t kRate = 22050;
constexpr int kChannel = 0;
constexpr uint32_t kChunkFrames = 512;
constexpr int kBufferCount = 6;

bool gReady = false;
core::AudioEngine* gEngine = nullptr;
std::vector<int16_t> gClips[core::kSfxCount][core::kMaxVariants];

int16_t* gBuffers[kBufferCount] = {};
ndspWaveBuf gWaveBufs[kBufferCount];

Thread gThread = nullptr;
LightEvent gWake;
volatile bool gQuit = false;

// Last mood queued (the scenes re-send the same mood every second or so).
bool gMoodSent = false;
core::Mood gMood = core::Mood::Meadow;

void onDspFrame(void*) { LightEvent_Signal(&gWake); }

void audioThread(void*) {
    while (!gQuit) {
        for (int i = 0; i < kBufferCount; i++) {
            ndspWaveBuf& wb = gWaveBufs[i];
            if (wb.status != NDSP_WBUF_FREE && wb.status != NDSP_WBUF_DONE) continue;
            gEngine->render(gBuffers[i], kChunkFrames);
            DSP_FlushDataCache(gBuffers[i], kChunkFrames * 2 * sizeof(int16_t));
            ndspChnWaveBufAdd(kChannel, &wb);
        }
        LightEvent_Wait(&gWake);
    }
}

void loadClips() {
    int loaded = 0;
    for (int i = 0; i < core::kSfxCount; i++) {
        const core::SfxDef& d = core::sfxDef(static_cast<core::SfxId>(i));
        for (int v = 0; v < d.variants; v++) {
            char path[96];
            std::snprintf(path, sizeof(path), "romfs:/sfx/%s_%d.pcm", d.name, v + 1);
            FILE* f = std::fopen(path, "rb");
            if (!f) {
                LOG("sfx missing: %s", path);
                continue;
            }
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            std::vector<int16_t>& pcm = gClips[i][v];
            if (size > 1) {
                pcm.resize(static_cast<size_t>(size) / 2);
                pcm.resize(std::fread(pcm.data(), 2, pcm.size(), f));
            }
            std::fclose(f);
            if (pcm.empty()) continue;
            core::audio::Clip c;
            c.samples = pcm.data();
            c.frames = static_cast<uint32_t>(pcm.size());
            c.sampleRate = kRate;
            gEngine->setClip(static_cast<core::SfxId>(i), v, c);
            loaded++;
        }
    }
    LOG("sfx: %d clips loaded", loaded);
}

void freeAll() {
    for (int16_t*& b : gBuffers) {
        if (b) linearFree(b);
        b = nullptr;
    }
    delete gEngine;
    gEngine = nullptr;
    for (auto& variants : gClips)
        for (auto& pcm : variants) std::vector<int16_t>().swap(pcm);
}

} // namespace

bool audioInit() {
    Result rc = ndspInit();
    if (R_FAILED(rc)) {
        LOG("ndspInit failed 0x%08lX (no dspfirm.cdc? sound disabled)", (unsigned long)rc);
        return false;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);

    gEngine = new (std::nothrow) core::AudioEngine(kRate, static_cast<uint32_t>(svcGetSystemTick()));
    if (!gEngine) {
        LOG("audio engine alloc failed - sound disabled");
        ndspExit();
        return false;
    }
    for (int16_t*& b : gBuffers) {
        b = static_cast<int16_t*>(linearAlloc(kChunkFrames * 2 * sizeof(int16_t)));
        if (!b) {
            LOG("audio buffer alloc failed - sound disabled");
            freeAll();
            ndspExit();
            return false;
        }
    }
    loadClips();

    ndspChnReset(kChannel);
    ndspChnSetInterp(kChannel, NDSP_INTERP_POLYPHASE);
    ndspChnSetRate(kChannel, static_cast<float>(kRate));
    ndspChnSetFormat(kChannel, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = {};
    mix[0] = mix[1] = 1.0f; // front left / right
    ndspChnSetMix(kChannel, mix);

    std::memset(gWaveBufs, 0, sizeof(gWaveBufs));
    for (int i = 0; i < kBufferCount; i++) {
        gWaveBufs[i].data_vaddr = gBuffers[i];
        gWaveBufs[i].nsamples = kChunkFrames;
    }

    LightEvent_Init(&gWake, RESET_ONESHOT);
    ndspSetCallback(onDspFrame, nullptr);
    gQuit = false;

    // Prefer the system core (Old 3DS lets an app use up to 30% of it) so
    // mixing never competes with the game loop; fall back to the app core.
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    APT_SetAppCpuTimeLimit(30);
    gThread = threadCreate(audioThread, nullptr, 32 * 1024, prio - 1, 1, false);
    if (!gThread) gThread = threadCreate(audioThread, nullptr, 32 * 1024, prio - 1, -2, false);
    if (!gThread) {
        LOG("audio thread failed to start - sound disabled");
        ndspSetCallback(nullptr, nullptr);
        freeAll();
        ndspExit();
        return false;
    }

    gReady = true;
    LOG("audio ready (%u Hz, %d x %u-frame buffers)", (unsigned)kRate, kBufferCount, (unsigned)kChunkFrames);
    return true;
}

void audioShutdown() {
    if (!gReady) return;
    gQuit = true;
    LightEvent_Signal(&gWake);
    threadJoin(gThread, U64_MAX);
    threadFree(gThread);
    gThread = nullptr;
    ndspSetCallback(nullptr, nullptr);
    ndspChnReset(kChannel);
    freeAll();
    ndspExit();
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

void updateMusic() {}

void setAmbience(const core::AmbienceState& state) {
    if (gReady) gEngine->postAmbience(state);
}

void setBusVolume(core::audio::Bus bus, float volume) {
    if (gReady) gEngine->postBusVolume(bus, volume);
}

void setMasterVolume(float volume) {
    if (gReady) gEngine->postMasterVolume(volume);
}

} // namespace platform
