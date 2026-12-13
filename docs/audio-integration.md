# Audio: how it fits together, and how to wire it in

This branch replaces the game's audio wholesale. Everything that makes
sound is now one host-tested engine in `source/core/`; a platform backend
only loads the clips, pulls stereo PCM from the engine and hands it to the
hardware. The 3DS backend is done (`source/platform/audio.cpp`). This page
says exactly what to do for the raylib backend on `web-port` and for the
scenes once the branches merge.

Listen first: [`docs/audio-demo.wav`](audio-demo.wav) (84 s, rendered by the
real engine at the 3DS's 22050 Hz: a meadow morning, farm work, a level-up,
dusk, rain, a campfire, the Snowlands and the mine; one music piece plays
and then rests, so the last half is ambience only).

## The engine

```
 game thread                       audio thread (3DS streaming thread /
 -----------                       raylib stream callback / a test)
 platform::playSfx(Chop)   ──┐     ┌────────────────────────────────────────┐
 platform::playSfxAt(..)   ──┤     │ AudioEngine::render(out, frames)       │
 platform::setMusicMood(..)──┼──►  │   drain SpscQueue<AudioCommand,64>     │
 platform::setAmbience(..) ──┤     │   Mixer::mix()                         │
 platform::setBusVolume(..)──┘     │     sfx/ui voices (24, prioritised) ─┐ │
       lock-free SPSC queue        │     MusicDirector  (music bus)  ─────┤ │
                                   │     Ambience       (ambience bus) ───┤ │
                                   │     bus gains x duck x fades, master,│ │
                                   │     soft limiter ─► int16 stereo  ◄──┘ │
                                   └────────────────────────────────────────┘
```

| File | What it is |
| --- | --- |
| `core/audio_mix.*` | `Mixer`: buses (music, sfx, ambience, ui) with volumes and fades, voice pool + stealing, pitch, equal-power pan, `spatialize()` (tile offset → gain/pan), ducking, soft limiter; `SpscQueue` |
| `core/synth.*` | DSP primitives: sine table, PolyBLEP pulse, triangle, ADSR, one-pole, SVF, noise |
| `core/sfx_bank.*` | `SfxId` (all 45 events) and the per-event table: variants, volume, pitch/volume jitter, bus, priority, cooldown, instance cap, ducks-music; `SfxPlayer` |
| `core/music.*` | `composeSong()` (AABA pieces over chord progressions, 10 moods), `SongPlayer` (the synth), `MusicDirector` (piece → 1-3 min silence → piece, crossfades) |
| `core/ambience.*` | `AmbienceState` → `ambienceTargets()`; `Ambience` renders birds, crickets, rain, wind, drips, fire and crossfades them |
| `core/audio_engine.*` | `AudioEngine`: all of the above behind `post*()` (game thread) and `render()` (audio thread) |
| `tools/prep_audio.py` | builds `sfx/<event>_<n>.pcm` from Kenney (CC0), the Sorry pack and procedural recipes |
| `tools/audio_demo.cpp` | renders `docs/audio-demo.wav` (`make -C tests demo`) |

`core/chip_synth.*` is gone; `core::generateBar()`/`renderChunk()` no longer
exist. `core::Mood::Calm`, `Happy` and `Spooky` still compile (aliases of
`Meadow`, `Title`, `Night`), as do `platform::Sfx::<anything that existed>`
(`platform::Sfx` is now `core::SfxId`), `playSfx`, `setMusicMood`,
`stopMusic` and `updateMusic`.

Clip format is unchanged: raw mono PCM16 LE, 22050 Hz. File names changed:
`sfx/chop.pcm` became `sfx/chop_1.pcm`, `chop_2.pcm`, ... (`sfxDef(id).name`
and `.variants` say which exist).

## 1. The raylib backend (`source/platform_raylib/audio.cpp` on `web-port`)

**Done** when main was merged into this branch: the file now follows the
version below.

Replace the whole file with the version below. It runs the engine at
44100 Hz (the 22050 Hz clips are resampled by the mixer; music and ambience
synthesise natively at the output rate, so the web/iOS build sounds better
than the 3DS one for free) and pulls it from raylib's stream callback.

- **Native (desktop/iOS)**: miniaudio calls the callback on its own thread.
  That is exactly the engine's threading model - the game thread only
  `post*()`s, the callback `render()`s.
- **Web (emscripten, no pthreads)**: miniaudio's Web Audio callback runs on
  the main thread between frames, so everything is single-threaded and the
  SPSC queue is trivially safe. Nothing else to do. Browsers start audio
  only after a user gesture; raylib resumes the context on the first
  tap/key, so the first moment may be silent.

```cpp
// raylib backend for platform/audio.h: loads the sfx bank and pulls
// core::AudioEngine's stereo output through a raylib AudioStream callback.
#include "platform/audio.h"

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include <raylib.h>

#include "core/audio_engine.h"
#include "platform/log.h"
#include "platform_raylib/paths.h"

namespace platform {

namespace {

constexpr unsigned kRate = 44100; // engine output; clips stay 22050 Hz
constexpr unsigned kClipRate = 22050;

bool gReady = false;
core::AudioEngine* gEngine = nullptr;
std::vector<int16_t> gClips[core::kSfxCount][core::kMaxVariants];
AudioStream gStream{};
bool gMoodSent = false;
core::Mood gMood = core::Mood::Meadow;

void pull(void* buffer, unsigned int frames) {
    gEngine->render(static_cast<int16_t*>(buffer), frames);
}

} // namespace

bool audioInit() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        LOG("audio device unavailable - playing silently");
        return false;
    }
    gEngine = new core::AudioEngine(kRate, static_cast<uint32_t>(std::time(nullptr)));
    int loaded = 0;
    for (int i = 0; i < core::kSfxCount; i++) {
        const core::SfxDef& d = core::sfxDef(static_cast<core::SfxId>(i));
        for (int v = 0; v < d.variants; v++) {
            std::string path = rl::assetPath(("sfx/" + std::string(d.name) + "_" + std::to_string(v + 1) + ".pcm").c_str());
            int size = 0;
            unsigned char* data = LoadFileData(path.c_str(), &size);
            if (!data || size < 2) {
                LOG("sfx missing: %s", path.c_str());
                if (data) UnloadFileData(data);
                continue;
            }
            std::vector<int16_t>& pcm = gClips[i][v];
            pcm.assign(reinterpret_cast<int16_t*>(data), reinterpret_cast<int16_t*>(data) + size / 2);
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
    // ~23ms per callback: low effect latency without risking underruns.
    SetAudioStreamBufferSizeDefault(1024);
    gStream = LoadAudioStream(kRate, 16, 2);
    SetAudioStreamCallback(gStream, pull);
    PlayAudioStream(gStream);
    gReady = true;
    return true;
}

void audioShutdown() {
    if (!gReady) return;
    StopAudioStream(gStream);
    UnloadAudioStream(gStream); // after this the callback never runs again
    CloseAudioDevice();
    delete gEngine;
    gEngine = nullptr;
    gReady = false;
}

void playSfx(Sfx sfx) {
    if (gReady) gEngine->postSfx(sfx);
}
void playSfxAt(Sfx sfx, float dx, float dy) {
    if (gReady) gEngine->postSfxAt(sfx, dx, dy);
}
void setMusicMood(core::Mood mood) {
    if (!gReady || (gMoodSent && mood == gMood)) return;
    gMoodSent = true;
    gMood = mood;
    gEngine->postMood(mood);
}
void stopMusic() {
    if (!gReady) return;
    gMoodSent = false;
    gEngine->postStopMusic();
}
void updateMusic() {} // the stream callback pulls; nothing to pump
void setAmbience(const core::AmbienceState& s) {
    if (gReady) gEngine->postAmbience(s);
}
void setBusVolume(core::audio::Bus bus, float v) {
    if (gReady) gEngine->postBusVolume(bus, v);
}
void setMasterVolume(float v) {
    if (gReady) gEngine->postMasterVolume(v);
}

} // namespace platform
```

Build glue on `web-port`:

- `CMakeLists.txt` globs `source/core/*.cpp`, so the new files are picked
  up and `chip_synth.cpp` drops out by itself. Re-run CMake once.
- The asset step that copies `sfx/*.pcm` into `assets/sfx/` needs no change
  (it copies whatever is there) - but make sure it copies the new names.
- `tests/Makefile` will conflict where both branches touched the music
  lines: keep this branch's `AUDIO_CORE` / `test_music` / `test_ambience` /
  `test_sfx_bank` / `test_audio_mix` entries and drop `test_chip_synth`.
- If a threaded web build is ever enabled (`-pthread`), nothing changes:
  the callback then runs on the audio worklet thread, which the queue
  already handles.

## 2. The scenes

None of this branch touches `source/scenes/`; the existing calls keep
working (and already get variants, jitter and the new mixer). These are
the additions, all in `world_scene.cpp` unless noted.

### Ambience state (once a second, next to the music mood)

`WorldScene` already re-evaluates the music mood about once a second
(`world_scene.cpp` ~line 266). Do the ambience there too:

```cpp
core::AmbienceState amb;
amb.region = regionFor(core::biomeAt(state_->worldSeed, px, py)); // see below
amb.darkness = core::darkness(now);
amb.raining = core::weatherAt(state_->worldSeed, now) == core::Weather::Rain;
amb.inMine = inMine_;            // whatever the scene uses for "in the mine"
amb.indoors = inInterior_;       // inside a house/interior
amb.fireDistance = nearestLitCampfire(px, py, 7); // tiles, or -1 if none within 7
platform::setAmbience(amb);
```

- `regionFor()`: `core::Biome::Meadow/Birch/Cherry/Pine/Snow` map 1:1 onto
  `core::Region`. `Region::Fall` is ready for when the fall biome lands.
- `nearestLitCampfire()`: scan the (2r+1)² tiles around the player for a
  lit campfire and return the Euclidean distance of the closest (cheap at
  1 Hz). Posting the state is cheap too; the engine crossfades over ~3 s,
  so a once-a-second update sounds continuous.
- On scene exit (title screen), post an all-quiet state, e.g.
  `amb.inMine = false; amb.indoors = true; amb.region = Region::Meadow; amb.darkness = 0.5f` -
  or simply `platform::setBusVolume(core::audio::Bus::Ambience, 0)` and
  restore it on entry.

### Music mood

Replace the day/`Spooky` toggle (lines ~43 and ~269) with:

```cpp
core::Mood moodFor(...) {
    if (bossFightActive_) return core::Mood::Boss;
    if (inMine_) return core::Mood::Mine;
    if (core::darkness(now) > 0.5f) return core::Mood::Night;
    switch (biome) {
        case core::Biome::Birch:  return core::Mood::Birch;
        case core::Biome::Cherry: return core::Mood::Cherry;
        case core::Biome::Pine:   return core::Mood::Pine;
        case core::Biome::Snow:   return core::Mood::Snow;
        default:                  return core::Mood::Meadow;
    }
}
```

`title_scene.cpp` keeps `setMusicMood(core::Mood::Happy)` (= `Title`, which
loops with only a 4 s breath). Calling `setMusicMood` every frame is fine:
the backend only queues a command when the mood changes, and the director
only crossfades when a piece is actually playing (in a silence it just
shortens the wait: ≤1 s for Boss/Mine/Title, ≤12 s otherwise).

### Footsteps

In the player movement code, accumulate distance walked and play one step
per stride:

```cpp
stepAccum_ += movedTiles;                       // this frame's distance
float stride = sprinting_ ? 0.32f : 0.45f;
if (stepAccum_ >= stride) {
    stepAccum_ -= stride;
    platform::playSfx(stepFor(tileUnderFeet, biomeHere, swimming_, inInterior_));
}
```

```cpp
platform::Sfx stepFor(const core::Tile& t, core::Biome b, bool swimming, bool indoors) {
    using S = platform::Sfx;
    if (swimming || t.terrain == core::Terrain::Water) return S::StepWater;
    if (indoors || t.terrain == core::Terrain::Floor || t.terrain == core::Terrain::PathPlank) return S::StepWood;
    if (b == core::Biome::Snow) return S::StepSnow;  // snow ground, ice
    if (t.terrain == core::Terrain::Grass) return S::StepGrass;
    return S::StepPath;                               // dirt, holes, paths, rails, mine floor
}
```

Footsteps are priority 30 with a cap of 2 instances, so they can never
crowd out an action sound. Reset `stepAccum_` when the player stops so the
first step lands promptly.

### Positional sounds

Anything the player doesn't do themselves should use `playSfxAt` with the
tile offset from the player instead of a distance gate:

- `world_scene.cpp` ~2275/2298/2319/2328 (clone workers):
  `if (nearPlayer) platform::playSfx(platform::Sfx::Chop);` →
  `platform::playSfxAt(platform::Sfx::Chop, tx - px, ty - py);` (and drop
  `nearPlayer` there: `spatialize()` fades to silence at 16 tiles and the
  engine doesn't even allocate a voice for an inaudible sound).
- Animals: when a critter idles near the player, occasionally (say a 1-in-600
  chance per frame per visible animal)
  `playSfxAt(Cluck/Moo/Oink/Meow/Yip, cx - px, cy - py)`; wolves `Howl` at
  night. Each has a cooldown in the table, so a field of chickens can't spam.

### New events to hook up

| Event | Where |
| --- | --- |
| `DoorOpen` / `DoorClose` | entering / leaving an interior (door tile interaction) |
| `Gate` | toggling a fence gate |
| `WaterPour` | watering-can use (today `Harvest`/none) |
| `Swing` | every tool/weapon swing, before the hit sound |
| `Eat` | eating food and drinking potions (already used for potions) |
| `UiOpen` / `UiClose` | opening / closing the menu, bag, shop, mailbox UI |
| `UiSelect` | moving the menu cursor (today `Ui`; keep `Ui` for confirm) |
| `CastBloom` / `CastFrost` / `CastEmber` / `CastHollow` | when a spell of that school is cast (magic.* on `claude/rpg-rules`) |
| `LevelUp`, `Tame` | already wired; both are jingles that duck the music |

### Volume menu

Add an Options panel (pause menu) with five 0-10 sliders: Master, Music,
Ambience, Effects, Interface. On change and once at startup:

```cpp
platform::setMasterVolume(master / 10.0f);
platform::setBusVolume(core::audio::Bus::Music,    music / 10.0f);
platform::setBusVolume(core::audio::Bus::Ambience, ambience / 10.0f);
platform::setBusVolume(core::audio::Bus::Sfx,      effects / 10.0f);
platform::setBusVolume(core::audio::Bus::Ui,       ui / 10.0f);
```

Defaults that match the engine's built-in mix: master 10, music 8 (0.85),
ambience 6, effects 10, interface 9. Persist the five bytes with the save
(append to the save format the usual save-safe way) or in a tiny
`settings.bin` next to it via `platform/save_io`. Changes are ramped inside
the mixer, so dragging a slider never clicks. Play `UiSelect` on each
slider step so the player hears the Effects/Interface level as they set it.

## 3. On the 3DS

- `audioInit()` creates the engine, loads `romfs:/sfx/*_n.pcm` (~2.4 MB on
  the normal heap; only the six 2 KB output buffers are linear memory),
  and starts the streaming thread on the system core (`APT_SetAppCpuTimeLimit(30)`;
  falls back to the app core). The thread wakes on ndsp's frame callback
  and keeps 6 × 512-frame buffers (~139 ms) queued.
- **Not yet verified on hardware.** The build links and every engine path
  is host-tested, but CPU headroom on an Old 3DS is an estimate (worst case
  ~16 music voices + 24 clip voices + ambience at 22050 Hz). If it
  stutters: lower `Mixer`'s voice count (audio_engine.cpp), `SongPlayer::kVoices`,
  or raise `kBufferCount`. The audio log line `audio ready (...)` confirms
  the thread started.

## 4. Regenerating things

```powershell
podman build -t myfarm-audio -f tools/audio.Containerfile tools
```

```powershell
podman run --rm -v "${PWD}:/project" -v "${PWD}/itch:/itch:ro" myfarm-audio python -I tools/prep_audio.py --itch /itch
```

```powershell
podman run --rm -v "${PWD}:/project" -w /project docker.io/devkitpro/devkitarm make -C tests run demo
```

The first two rebuild `sfx/` (Kenney pack extracted under `itch/Kenney/`,
Sorry pack under `itch/SproutLands/`); the last runs the tests and
re-renders `docs/audio-demo.wav`. To change how an event sounds, edit its
recipe in `tools/prep_audio.py` (`bank()`) and its volume/jitter/priority in
`core/sfx_bank.cpp`; keep the variant counts in step (the test checks).
