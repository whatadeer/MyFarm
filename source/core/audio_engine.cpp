#include "core/audio_engine.h"

namespace core {

AudioEngine::AudioEngine(uint32_t sampleRate, uint32_t seed)
    : mixer_(sampleRate, 24),
      sfx_(mixer_, seed),
      music_(mixer_.sampleRate(), seed * 2654435761u + 1u),
      ambience_(mixer_.sampleRate(), seed ^ 0xA3B1C2D4u) {
    mixer_.setSource(audio::Bus::Music, &music_);
    mixer_.setSource(audio::Bus::Ambience, &ambience_);
    // Starting mix: music sits under the action, the ambience bed under that.
    mixer_.setBusVolume(audio::Bus::Music, 0.85f);
    mixer_.setBusVolume(audio::Bus::Ambience, 0.6f);
    mixer_.setBusVolume(audio::Bus::Sfx, 1.0f);
    mixer_.setBusVolume(audio::Bus::Ui, 0.9f);
}

void AudioEngine::post(const AudioCommand& cmd) {
    if (!queue_.push(cmd)) dropped_++; // full: a dropped click beats a stall
}

void AudioEngine::postSfx(SfxId id) {
    AudioCommand c;
    c.type = AudioCommand::Type::PlaySfx;
    c.sfx = id;
    post(c);
}

void AudioEngine::postSfxAt(SfxId id, float dxTiles, float dyTiles) {
    AudioCommand c;
    c.type = AudioCommand::Type::PlaySfxAt;
    c.sfx = id;
    c.a = dxTiles;
    c.b = dyTiles;
    post(c);
}

void AudioEngine::postMood(Mood mood) {
    AudioCommand c;
    c.type = AudioCommand::Type::SetMood;
    c.mood = mood;
    post(c);
}

void AudioEngine::postStopMusic() {
    AudioCommand c;
    c.type = AudioCommand::Type::StopMusic;
    post(c);
}

void AudioEngine::postAmbience(const AmbienceState& state) {
    AudioCommand c;
    c.type = AudioCommand::Type::SetAmbience;
    c.ambience = state;
    post(c);
}

void AudioEngine::postBusVolume(audio::Bus bus, float volume) {
    AudioCommand c;
    c.type = AudioCommand::Type::SetBusVolume;
    c.bus = bus;
    c.a = volume;
    post(c);
}

void AudioEngine::postMasterVolume(float volume) {
    AudioCommand c;
    c.type = AudioCommand::Type::SetMaster;
    c.a = volume;
    post(c);
}

void AudioEngine::apply(const AudioCommand& c) {
    switch (c.type) {
    case AudioCommand::Type::PlaySfx:
        sfx_.play(c.sfx);
        break;
    case AudioCommand::Type::PlaySfxAt:
        sfx_.play(c.sfx, audio::spatialize(c.a, c.b));
        break;
    case AudioCommand::Type::SetMood:
        music_.setMood(c.mood);
        break;
    case AudioCommand::Type::StopMusic:
        music_.stop();
        break;
    case AudioCommand::Type::SetAmbience:
        ambience_.setState(c.ambience);
        break;
    case AudioCommand::Type::SetBusVolume:
        mixer_.setBusVolume(c.bus, c.a);
        break;
    case AudioCommand::Type::SetMaster:
        mixer_.setMasterVolume(c.a);
        break;
    }
}

void AudioEngine::render(int16_t* out, uint32_t frames) {
    AudioCommand c;
    while (queue_.pop(c)) apply(c);
    mixer_.mix(out, frames);
}

} // namespace core
