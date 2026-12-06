#pragma once

#include <cstdint>
#include <vector>

#include "core/audio_mix.h"
#include "core/synth.h"

// Procedural music, in three layers:
//
//   composeSong()  - a pure function of (mood, seed, sampleRate) that writes
//                    a whole short piece as note events: a chord
//                    progression, an AABA form whose A melody is one
//                    repeating motif, bass, arpeggio/pad accompaniment and
//                    light percussion, all in the mood's key, mode and
//                    tempo.
//   SongPlayer     - renders one Song to stereo floats with ADSR'd,
//                    band-limited voices (PolyBLEP pulse, triangle,
//                    Karplus-Strong pluck, FM bell) and a ping-pong echo.
//   MusicDirector  - the StereoSource the mixer's music bus plays: a piece,
//                    then 1-3 minutes of silence that only the ambience
//                    fills, then another piece; crossfades when the mood
//                    changes.
//
// Everything is deterministic: the same (mood, seed) gives the same notes,
// and rendering a song in one call or in many small chunks gives bit-
// identical samples.
namespace core {

enum class Mood : uint8_t {
    Title = 0,
    Meadow,
    Birch,
    Cherry,
    Pine,
    Snow,  // the Snowlands
    Fall,  // the dying land
    Night,
    Mine,
    Boss,
    Count,
    // Names the 3DS scenes already use (kept source-compatible).
    Calm = Meadow,
    Happy = Title,
    Spooky = Night,
};
constexpr int kMoodCount = static_cast<int>(Mood::Count);
const char* moodName(Mood mood);

// Small deterministic PRNG (xorshift32). Zero seeds are nudged off zero.
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}
    uint32_t next();
    float nextFloat();      // [0,1)
    int nextInt(int count); // [0,count) - count must be > 0
};

// Spreads `hits` pulses as evenly as possible across `steps` slots
// (Bjorklund-equivalent). hits<=0 -> all false; hits>=steps -> all true.
std::vector<bool> euclideanRhythm(int steps, int hits);

enum class Instr : uint8_t { Lead, Pluck, Bass, Pad, Bell, Kick, Hat, Shaker, Count };

struct NoteEvent {
    uint32_t start = 0;  // sample offset within the song
    uint32_t length = 0; // gate length in samples (release rings past it)
    uint8_t midi = 60;
    Instr instr = Instr::Lead;
    uint8_t velocity = 100; // 1..127
    bool melody = false;    // part of the main melody line (for tests)
};

struct Section {
    char label = 'A'; // 'I'ntro, 'A', 'a' (A with a cadence variation), 'B', 'O'utro
    uint16_t firstBar = 0;
    uint16_t bars = 0;
};

struct Song {
    Mood mood = Mood::Meadow;
    uint32_t sampleRate = 22050;
    float bpm = 90.0f;
    uint32_t samplesPerStep = 0; // one 16th note
    uint32_t samplesPerBar = 0;  // 16 steps
    uint32_t musicSamples = 0;   // bars x samplesPerBar
    uint32_t totalSamples = 0;   // + release/echo tail
    int keyRoot = 60;            // MIDI note of the tonic (melody octave)
    int8_t mode[7] = {0, 2, 4, 5, 7, 9, 11};
    std::vector<int8_t> barChord; // scale degree (0..6) of each bar's triad
    std::vector<Section> form;
    std::vector<NoteEvent> notes; // sorted by start
    float echoMix = 0.25f;
    float gain = 1.0f;
};

Song composeSong(Mood mood, uint32_t seed, uint32_t sampleRate);

// Is `midi` (any octave) a tone of bar `bar`'s triad?
bool isChordTone(const Song& song, int bar, int midi);

class SongPlayer {
public:
    static constexpr int kVoices = 16;
    static constexpr int kPluckLen = 1024;

    explicit SongPlayer(uint32_t sampleRate = 22050);

    void start(const Song& song);
    void clear() { active_ = false; }
    bool active() const { return active_; }
    bool finished() const { return !active_ || cursor_ >= song_.totalSamples; }
    uint32_t cursor() const { return cursor_; }
    const Song& song() const { return song_; }

    // Overwrites `lr` with `frames` stereo frames (silence when finished).
    void render(float* lr, uint32_t frames);

private:
    struct Voice {
        bool on = false;
        Instr instr = Instr::Lead;
        uint32_t age = 0;
        uint32_t gate = 0;
        float freq = 0.0f, dt = 0.0f, phase = 0.0f, phase2 = 0.0f, modPhase = 0.0f;
        float k1 = 0.0f, k2 = 0.0f; // per-instrument decaying parameter (bell FM index, kick pitch)
        float amp = 0.0f, gl = 0.0f, gr = 0.0f, send = 0.0f;
        synth::Adsr env;
        synth::OnePole lp;
        synth::OnePole lp2;
        synth::Noise noise;
        float pluck[kPluckLen];
        int pluckLen = 0, pluckPos = 0;
    };

    void startVoice(const NoteEvent& e, uint32_t index);
    void renderVoice(Voice& v, float& l, float& r, float& sendL, float& sendR);

    uint32_t sampleRate_;
    Song song_;
    bool active_ = false;
    uint32_t cursor_ = 0;
    size_t nextEvent_ = 0;
    Voice voices_[kVoices];
    // Ping-pong echo.
    std::vector<float> echoL_, echoR_;
    uint32_t echoLen_ = 1, echoPos_ = 0;
    synth::OnePole echoTone_[2];
};

class MusicDirector : public audio::StereoSource {
public:
    enum class State : uint8_t { Stopped, Playing, Gap };

    MusicDirector(uint32_t sampleRate, uint32_t seed);

    // The mood the music should be in. The first call starts a piece;
    // later calls with a different mood crossfade (when a piece is
    // playing) or shorten the current silence (when one isn't).
    void setMood(Mood mood);
    // Fades out and stays silent until the next setMood().
    void stop(float fadeSeconds = 1.5f);
    // Silence between pieces, seconds (default 60..180).
    void setGapRange(float minSeconds, float maxSeconds);

    State state() const { return state_; }
    Mood mood() const { return mood_; }
    float gapRemainingSeconds() const { return static_cast<float>(gapRemaining_) / sampleRate_; }
    uint32_t piecesStarted() const { return pieces_; }
    bool crossfading() const;
    const SongPlayer& currentPlayer() const { return slots_[current_]; }

    void render(float* lr, uint32_t frames) override;

private:
    void tick(); // state machine; runs every kTick frames
    void startPiece(float fadeInSeconds);
    uint32_t gapFor(Mood mood);

    static constexpr uint32_t kTick = 64;
    uint32_t sampleRate_;
    uint32_t seed_;
    State state_ = State::Stopped;
    Mood mood_ = Mood::Meadow;
    bool moodSet_ = false;
    SongPlayer slots_[2];
    float gain_[2] = {0.0f, 0.0f};
    float target_[2] = {0.0f, 0.0f};
    float step_[2] = {0.0f, 0.0f};
    int current_ = 0;
    uint32_t pieces_ = 0;
    uint32_t gapRemaining_ = 0;
    uint32_t pendingStart_ = 0; // frames until a crossfade's new piece starts
    bool pending_ = false;
    float gapMin_ = 60.0f, gapMax_ = 180.0f;
    uint32_t tickPos_ = 0;
    float scratch_[2 * kTick];
};

} // namespace core
