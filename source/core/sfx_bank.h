#pragma once

#include <cstdint>

#include "core/audio_mix.h"
#include "core/music.h"

// Every one-shot sound event the game can fire, and how each one plays:
// which clip variants it has, its volume, how much its pitch and volume
// wander between plays (so ten chops in a row sound like ten chops, not a
// machine gun), its bus, its priority for the voice pool, and how often it
// may retrigger.
//
// Clips are sfx/<name>_<n>.pcm (n = 1..variants), mono PCM16 @ 22050Hz,
// written by tools/prep_audio.py. tests/test_sfx_bank.cpp checks that every
// variant this table names exists on disk.
namespace core {

enum class SfxId : uint8_t {
    // --- The original 22 events (order kept: scenes use these names) ---
    Till = 0,
    Dig,
    Chop,
    Mine,
    Demolish,
    Plant,
    Place,
    Harvest,
    LevelUp, // a jingle: ducks the music
    Deny,
    Ui,
    Bite,    // fish on the line
    Splash,  // reel-in catch / entering water
    Eat,     // eating or drinking
    Hurt,    // player takes damage
    Hit,     // striking an enemy
    Kill,    // enemy defeated
    Bonk,    // hammer on rock
    Mail,    // checking the mailbox
    Chime,   // furniture variant cycle
    Tame,    // taming a wild animal
    Descend, // riding the mineshaft down
    // --- Footsteps, one per surface ---
    StepGrass,
    StepPath,
    StepWood,
    StepSnow,
    StepWater,
    // --- World ---
    DoorOpen,
    DoorClose,
    Gate,
    WaterPour,
    Swing, // a tool or weapon whoosh
    // --- UI ---
    UiOpen,
    UiClose,
    UiSelect,
    // --- Animals (procedural) ---
    Cluck,
    Moo,
    Oink,
    Meow,
    Howl,
    Yip,
    // --- Magic casts, one per school (procedural) ---
    CastBloom,
    CastFrost,
    CastEmber,
    CastHollow,
    Count,
};
constexpr int kSfxCount = static_cast<int>(SfxId::Count);
constexpr int kMaxVariants = 4;

struct SfxDef {
    const char* name;      // file stem: sfx/<name>_<n>.pcm
    uint8_t variants;      // 1..kMaxVariants
    float volume;          // 0..1 base gain
    float pitchJitter;     // +- fraction, e.g. 0.06 = up to 6% up or down
    float volumeJitter;    // +- fraction of volume
    audio::Bus bus;
    uint8_t priority;      // voice-pool priority (higher survives)
    uint16_t cooldownMs;   // minimum spacing between two plays
    uint8_t maxInstances;  // concurrent plays of this event (oldest is cut)
    bool ducksMusic;       // jingles: dip the music bus while they play
};

const SfxDef& sfxDef(SfxId id);

// Plays SfxIds through a Mixer: picks a variant (never the same one twice
// in a row), applies the pitch/volume jitter, enforces cooldown and the
// instance cap, applies Spatial gain/pan, and ducks the music for jingles.
class SfxPlayer {
public:
    SfxPlayer(audio::Mixer& mixer, uint32_t seed);

    // Registers clip `variant` (0-based) of `id`. Clips are borrowed.
    void setClip(SfxId id, int variant, const audio::Clip& clip);
    bool hasClip(SfxId id) const;

    audio::VoiceHandle play(SfxId id, const audio::Spatial& where = audio::Spatial{});

    // Exposed for tests.
    int lastVariant(SfxId id) const { return last_[static_cast<int>(id)]; }

private:
    audio::Mixer& mixer_;
    Rng rng_;
    audio::Clip clips_[kSfxCount][kMaxVariants];
    int8_t last_[kSfxCount];
    uint64_t lastAt_[kSfxCount];
    bool played_[kSfxCount];
    audio::VoiceHandle live_[kSfxCount][4];
};

} // namespace core
