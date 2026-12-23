#pragma once

#include <cstdint>

#include "core/ambience.h"
#include "core/audio_mix.h"
#include "core/music.h"
#include "core/sfx_bank.h"

// The whole game soundscape behind one object: a Mixer with the SfxPlayer
// on its sfx/ui buses, the MusicDirector on the music bus and the Ambience
// bed on the ambience bus.
//
// Two threads use it:
//   - the game (main) thread calls the post*() methods. They only push a
//     small POD command onto a lock-free SPSC queue, so they never block on
//     the mixer;
//   - the audio thread (or whatever pulls audio: a raylib stream callback,
//     the 3DS streaming thread, a test) calls render(), which first applies
//     every queued command and then mixes.
// Setup (setClip, the constructor) happens before the audio thread starts.
// For single-threaded use (tests, the demo renderer, a web build without
// threads) just call post*() and render() from the same thread.
namespace core {

struct AudioCommand {
    enum class Type : uint8_t { PlaySfx, PlaySfxAt, SetMood, StopMusic, SetAmbience, SetBusVolume, SetMaster };
    Type type = Type::PlaySfx;
    SfxId sfx = SfxId::Ui;
    Mood mood = Mood::Meadow;
    audio::Bus bus = audio::Bus::Sfx;
    float a = 0.0f, b = 0.0f; // dx/dy tiles, or volume in a
    AmbienceState ambience;
};

// The engine's own level per bus, in audio::Bus order (music, sfx, ambience,
// ui): music sits under the action, the ambience bed under that. Player
// volume settings scale these.
constexpr float kBusLevel[audio::kBusCount] = {0.85f, 1.0f, 0.6f, 0.9f};

class AudioEngine {
public:
    AudioEngine(uint32_t sampleRate, uint32_t seed);

    uint32_t sampleRate() const { return mixer_.sampleRate(); }

    // --- setup (before the audio thread runs) ---
    void setClip(SfxId id, int variant, const audio::Clip& clip) { sfx_.setClip(id, variant, clip); }

    // --- game thread ---
    void postSfx(SfxId id);
    void postSfxAt(SfxId id, float dxTiles, float dyTiles);
    void postMood(Mood mood);
    void postStopMusic();
    void postAmbience(const AmbienceState& state);
    void postBusVolume(audio::Bus bus, float volume);
    void postMasterVolume(float volume);

    // --- audio thread ---
    void render(int16_t* interleavedStereo, uint32_t frames);

    // Direct access for tests and single-threaded tools. Not thread-safe.
    audio::Mixer& mixer() { return mixer_; }
    SfxPlayer& sfx() { return sfx_; }
    MusicDirector& music() { return music_; }
    Ambience& ambience() { return ambience_; }
    void apply(const AudioCommand& cmd);
    uint32_t droppedCommands() const { return dropped_; }

private:
    void post(const AudioCommand& cmd);

    audio::Mixer mixer_;
    SfxPlayer sfx_;
    MusicDirector music_;
    Ambience ambience_;
    audio::SpscQueue<AudioCommand, 64> queue_;
    uint32_t dropped_ = 0;
};

} // namespace core
