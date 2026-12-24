#pragma once

#include "core/ambience.h"
#include "core/audio_mix.h"
#include "core/music.h"
#include "core/sfx_bank.h"

namespace platform {

// Every sound now goes through core::AudioEngine (core/audio_engine.h): a
// software mixer with buses, a 24-voice pool with priorities, per-event
// variants/jitter (core/sfx_bank.h), procedural music (core/music.h) and a
// procedural ambience bed (core/ambience.h). The platform layer only loads
// the clips, runs the engine on a streaming thread and ships its stereo
// output to the hardware.
//
// `platform::Sfx::Chop` etc. keep compiling: Sfx is the core event enum.
using Sfx = core::SfxId;

// With no audio device, audioInit() quietly leaves audio disabled and every
// call below becomes a no-op rather than an error the player must care about.
// Returns whether sound is actually available.
bool audioInit();
void audioShutdown();

// One-shot effects. All of these are cheap and non-blocking (they queue a
// command for the audio thread) and must be called from the main thread.
void playSfx(Sfx sfx);
// Positional: offset of the sound from the player in tiles (+x right,
// +y down). Pans and attenuates; silent beyond ~16 tiles.
void playSfxAt(Sfx sfx, float dxTiles, float dyTiles);

// Music: sparse procedural pieces with silence between them (see
// core::MusicDirector). setMusicMood() starts music on the first call;
// later calls with a different mood crossfade, so calling it every frame
// is harmless - it's a target, not an instant switch.
void setMusicMood(core::Mood mood);
void stopMusic();
// Kept for source compatibility: the stream callback pulls audio, so this
// does nothing. (Threadless backends would pump audio from it.)
void updateMusic();

// Player volume settings, 0..1 (Settings in the pause menu). Kept between
// sessions by the platform (see platform/system.h's settings file).
float musicVolume();
float sfxVolume();
void setMusicVolume(float v);
void setSfxVolume(float v);

// The ambience bed: describe where the player is and the engine picks and
// crossfades the layers (birds, crickets, rain, wind, drips, fire). Silent
// until the first call; cheap to call often, like setMusicMood().
void setAmbience(const core::AmbienceState& state);

// Raw mixer levels, 0..1. The player's settings above also set the bus
// levels, so the last call wins.
void setBusVolume(core::audio::Bus bus, float volume);
void setMasterVolume(float volume);

} // namespace platform
