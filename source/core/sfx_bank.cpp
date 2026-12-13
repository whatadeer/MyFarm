#include "core/sfx_bank.h"

namespace core {

namespace {

using audio::Bus;

// Priority bands: a jingle or UI feedback is never cut off by a footstep;
// the player's own actions outrank the world around them.
constexpr uint8_t kPrioStep = 30;
constexpr uint8_t kPrioAnimal = 60;
constexpr uint8_t kPrioWorld = 90;
constexpr uint8_t kPrioAction = 120;
constexpr uint8_t kPrioCombat = 150;
constexpr uint8_t kPrioHurt = 180;
constexpr uint8_t kPrioUi = 200;
constexpr uint8_t kPrioJingle = 220;

// Order MUST match SfxId. Variant counts MUST match tools/prep_audio.py
// (tests/test_sfx_bank.cpp checks the files exist).
//  name          var  vol   pitch  vol±  bus        prio         cd   inst ducks
const SfxDef kDefs[kSfxCount] = {
    {"till",        3, 0.80f, 0.07f, 0.10f, Bus::Sfx, kPrioAction,  60, 2, false},
    {"dig",         3, 0.85f, 0.07f, 0.10f, Bus::Sfx, kPrioAction,  60, 2, false},
    {"chop",        3, 0.85f, 0.06f, 0.10f, Bus::Sfx, kPrioAction,  50, 3, false},
    {"mine",        4, 0.80f, 0.06f, 0.10f, Bus::Sfx, kPrioAction,  50, 3, false},
    {"demolish",    3, 0.85f, 0.05f, 0.08f, Bus::Sfx, kPrioAction,  80, 2, false},
    {"plant",       3, 0.70f, 0.08f, 0.10f, Bus::Sfx, kPrioAction,  40, 2, false},
    {"place",       3, 0.75f, 0.06f, 0.10f, Bus::Sfx, kPrioAction,  40, 2, false},
    {"harvest",     3, 0.75f, 0.08f, 0.10f, Bus::Sfx, kPrioAction,  40, 3, false},
    {"levelup",     2, 0.80f, 0.00f, 0.00f, Bus::Ui,  kPrioJingle, 400, 1, true},
    {"deny",        2, 0.60f, 0.03f, 0.05f, Bus::Ui,  kPrioUi,     150, 1, false},
    {"ui",          3, 0.45f, 0.04f, 0.05f, Bus::Ui,  kPrioUi,      30, 2, false},
    {"bite",        2, 0.85f, 0.05f, 0.05f, Bus::Sfx, kPrioCombat, 300, 1, false},
    {"splash",      3, 0.75f, 0.08f, 0.10f, Bus::Sfx, kPrioAction, 120, 2, false},
    {"eat",         3, 0.70f, 0.06f, 0.08f, Bus::Sfx, kPrioAction, 200, 1, false},
    {"hurt",        2, 0.85f, 0.05f, 0.05f, Bus::Sfx, kPrioHurt,   150, 1, false},
    {"hit",         3, 0.75f, 0.07f, 0.10f, Bus::Sfx, kPrioCombat,  50, 3, false},
    {"kill",        2, 0.80f, 0.05f, 0.05f, Bus::Sfx, kPrioCombat, 100, 2, false},
    {"bonk",        3, 0.75f, 0.07f, 0.10f, Bus::Sfx, kPrioAction,  50, 2, false},
    {"mail",        3, 0.70f, 0.05f, 0.08f, Bus::Sfx, kPrioAction, 200, 1, false},
    {"chime",       2, 0.60f, 0.00f, 0.05f, Bus::Sfx, kPrioAction, 100, 1, false},
    {"tame",        2, 0.75f, 0.00f, 0.00f, Bus::Ui,  kPrioJingle, 400, 1, true},
    {"descend",     2, 0.80f, 0.03f, 0.05f, Bus::Sfx, kPrioAction, 500, 1, false},
    {"step_grass",  4, 0.35f, 0.08f, 0.15f, Bus::Sfx, kPrioStep,   120, 2, false},
    {"step_path",   4, 0.38f, 0.08f, 0.15f, Bus::Sfx, kPrioStep,   120, 2, false},
    {"step_wood",   3, 0.40f, 0.07f, 0.15f, Bus::Sfx, kPrioStep,   120, 2, false},
    {"step_snow",   3, 0.40f, 0.08f, 0.15f, Bus::Sfx, kPrioStep,   120, 2, false},
    {"step_water",  3, 0.40f, 0.08f, 0.15f, Bus::Sfx, kPrioStep,   120, 2, false},
    {"door_open",   2, 0.70f, 0.04f, 0.05f, Bus::Sfx, kPrioWorld,  200, 1, false},
    {"door_close",  3, 0.70f, 0.04f, 0.05f, Bus::Sfx, kPrioWorld,  200, 1, false},
    {"gate",        2, 0.65f, 0.05f, 0.05f, Bus::Sfx, kPrioWorld,  200, 1, false},
    {"water_pour",  2, 0.65f, 0.04f, 0.05f, Bus::Sfx, kPrioAction, 300, 1, false},
    {"swing",       4, 0.45f, 0.08f, 0.12f, Bus::Sfx, kPrioAction,  60, 2, false},
    {"ui_open",     2, 0.55f, 0.02f, 0.05f, Bus::Ui,  kPrioUi,      80, 1, false},
    {"ui_close",    2, 0.50f, 0.02f, 0.05f, Bus::Ui,  kPrioUi,      80, 1, false},
    {"ui_select",   2, 0.40f, 0.03f, 0.05f, Bus::Ui,  kPrioUi,      30, 2, false},
    {"cluck",       3, 0.55f, 0.07f, 0.10f, Bus::Sfx, kPrioAnimal, 400, 2, false},
    {"moo",         2, 0.60f, 0.05f, 0.10f, Bus::Sfx, kPrioAnimal, 900, 1, false},
    {"oink",        3, 0.55f, 0.07f, 0.10f, Bus::Sfx, kPrioAnimal, 500, 2, false},
    {"meow",        2, 0.55f, 0.06f, 0.10f, Bus::Sfx, kPrioAnimal, 700, 1, false},
    {"howl",        2, 0.65f, 0.04f, 0.05f, Bus::Sfx, kPrioWorld, 2000, 1, false},
    {"yip",         3, 0.55f, 0.07f, 0.10f, Bus::Sfx, kPrioAnimal, 300, 2, false},
    {"cast_bloom",  2, 0.75f, 0.03f, 0.05f, Bus::Sfx, kPrioCombat, 150, 2, false},
    {"cast_frost",  2, 0.75f, 0.03f, 0.05f, Bus::Sfx, kPrioCombat, 150, 2, false},
    {"cast_ember",  2, 0.75f, 0.03f, 0.05f, Bus::Sfx, kPrioCombat, 150, 2, false},
    {"cast_hollow", 2, 0.75f, 0.03f, 0.05f, Bus::Sfx, kPrioCombat, 150, 2, false},
};

} // namespace

const SfxDef& sfxDef(SfxId id) {
    int i = static_cast<int>(id);
    if (i < 0 || i >= kSfxCount) i = static_cast<int>(SfxId::Ui);
    return kDefs[i];
}

SfxPlayer::SfxPlayer(audio::Mixer& mixer, uint32_t seed) : mixer_(mixer), rng_(seed ^ 0x51F15EEDu) {
    for (int i = 0; i < kSfxCount; i++) {
        last_[i] = -1;
        lastAt_[i] = 0;
        played_[i] = false;
        for (audio::VoiceHandle& h : live_[i]) h = audio::kNoVoice;
    }
}

void SfxPlayer::setClip(SfxId id, int variant, const audio::Clip& clip) {
    int i = static_cast<int>(id);
    if (i < 0 || i >= kSfxCount || variant < 0 || variant >= kMaxVariants) return;
    clips_[i][variant] = clip;
}

bool SfxPlayer::hasClip(SfxId id) const {
    int i = static_cast<int>(id);
    if (i < 0 || i >= kSfxCount) return false;
    for (const audio::Clip& c : clips_[i]) {
        if (c.valid()) return true;
    }
    return false;
}

audio::VoiceHandle SfxPlayer::play(SfxId id, const audio::Spatial& where) {
    int i = static_cast<int>(id);
    if (i < 0 || i >= kSfxCount) return audio::kNoVoice;
    const SfxDef& d = kDefs[i];
    if (where.gain <= 0.001f) return audio::kNoVoice;

    const uint64_t now = mixer_.now();
    const uint64_t cooldown = static_cast<uint64_t>(d.cooldownMs) * mixer_.sampleRate() / 1000u;
    if (played_[i] && now - lastAt_[i] < cooldown) return audio::kNoVoice;

    // Variants that actually loaded; pick one at random, never repeating
    // the last when there's a choice.
    int avail[kMaxVariants];
    int n = 0;
    for (int v = 0; v < d.variants && v < kMaxVariants; v++) {
        if (clips_[i][v].valid() && (v != last_[i] || d.variants == 1)) avail[n++] = v;
    }
    if (n == 0 && last_[i] >= 0 && clips_[i][last_[i]].valid()) avail[n++] = last_[i];
    if (n == 0) return audio::kNoVoice;
    int variant = avail[rng_.nextInt(n)];

    // Instance cap: retire the oldest live instance of this event.
    int cap = d.maxInstances < 1 ? 1 : (d.maxInstances > 4 ? 4 : d.maxInstances);
    // Compact the live list (oldest first), dropping finished voices.
    int liveCount = 0;
    for (int k = 0; k < cap; k++) {
        if (mixer_.isPlaying(live_[i][k])) live_[i][liveCount++] = live_[i][k];
    }
    for (int k = liveCount; k < cap; k++) live_[i][k] = audio::kNoVoice;
    if (liveCount >= cap) {
        mixer_.stop(live_[i][0], 0.02f);
        for (int k = 0; k + 1 < cap; k++) live_[i][k] = live_[i][k + 1];
        live_[i][cap - 1] = audio::kNoVoice;
    }

    audio::PlayParams p;
    p.bus = d.bus;
    p.priority = d.priority;
    float pj = (rng_.nextFloat() * 2.0f - 1.0f) * d.pitchJitter;
    float vj = (rng_.nextFloat() * 2.0f - 1.0f) * d.volumeJitter;
    p.pitch = 1.0f + pj;
    p.volume = d.volume * (1.0f + vj) * where.gain;
    p.pan = where.pan;

    audio::VoiceHandle h = mixer_.play(clips_[i][variant], p);
    if (h == audio::kNoVoice) return h;
    last_[i] = static_cast<int8_t>(variant);
    lastAt_[i] = now;
    played_[i] = true;
    for (int k = 0; k < cap; k++) {
        if (live_[i][k] == audio::kNoVoice) {
            live_[i][k] = h;
            break;
        }
    }
    if (d.ducksMusic) {
        const audio::Clip& c = clips_[i][variant];
        float seconds = static_cast<float>(c.frames) / static_cast<float>(c.sampleRate ? c.sampleRate : 22050);
        mixer_.duck(Bus::Music, 0.3f, seconds);
        mixer_.duck(Bus::Ambience, 0.6f, seconds);
    }
    return h;
}

} // namespace core
