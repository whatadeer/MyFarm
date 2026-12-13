#include "core/music.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace core {

// --- Rng / rhythm ----------------------------------------------------------

uint32_t Rng::next() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float Rng::nextFloat() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }

int Rng::nextInt(int count) { return static_cast<int>(next() % static_cast<uint32_t>(count)); }

std::vector<bool> euclideanRhythm(int steps, int hits) {
    if (steps <= 0) return {};
    std::vector<bool> out(static_cast<size_t>(steps), false);
    if (hits <= 0) return out;
    if (hits >= steps) {
        std::fill(out.begin(), out.end(), true);
        return out;
    }
    int bucket = 0;
    for (int i = 0; i < steps; i++) {
        bucket += hits;
        if (bucket >= steps) {
            bucket -= steps;
            out[static_cast<size_t>(i)] = true;
        }
    }
    // Rotate so the pattern starts on a hit (downbeat).
    auto first = std::find(out.begin(), out.end(), true);
    std::rotate(out.begin(), first, out.end());
    return out;
}

const char* moodName(Mood mood) {
    static const char* kNames[kMoodCount] = {"title", "meadow", "birch", "cherry", "pine",
                                             "snow",  "fall",   "night", "mine",   "boss"};
    int i = static_cast<int>(mood);
    return (i >= 0 && i < kMoodCount) ? kNames[i] : "?";
}

// --- Composition -----------------------------------------------------------

namespace {

constexpr int8_t kIonian[7] = {0, 2, 4, 5, 7, 9, 11};
constexpr int8_t kLydian[7] = {0, 2, 4, 6, 7, 9, 11};
constexpr int8_t kMixolydian[7] = {0, 2, 4, 5, 7, 9, 10};
constexpr int8_t kDorian[7] = {0, 2, 3, 5, 7, 9, 10};
constexpr int8_t kAeolian[7] = {0, 2, 3, 5, 7, 8, 10};
constexpr int8_t kPhrygian[7] = {0, 1, 3, 5, 7, 8, 10};
constexpr int8_t kHarmonicMinor[7] = {0, 2, 3, 5, 7, 8, 11};

// Four-chord progressions as scale degrees (0 = tonic triad).
using Prog = int8_t[4];
constexpr Prog kMajorA[] = {{0, 4, 5, 3}, {0, 3, 0, 4}, {0, 5, 3, 4}, {0, 2, 3, 4}, {0, 3, 4, 3}};
constexpr Prog kMajorB[] = {{3, 4, 2, 5}, {5, 3, 0, 4}, {3, 0, 3, 4}, {5, 2, 3, 4}};
constexpr Prog kMinorA[] = {{0, 6, 5, 6}, {0, 3, 5, 4}, {0, 5, 2, 6}, {0, 3, 0, 6}};
constexpr Prog kMinorB[] = {{5, 6, 0, 0}, {3, 4, 5, 6}, {2, 6, 3, 4}, {5, 3, 6, 4}};
constexpr Prog kMineA[] = {{0, 1, 0, 6}, {0, 0, 1, 0}, {0, 6, 5, 1}};
constexpr Prog kMineB[] = {{5, 1, 6, 0}, {3, 1, 0, 6}};
constexpr Prog kBossA[] = {{0, 5, 6, 4}, {0, 3, 4, 4}, {0, 5, 3, 4}};
constexpr Prog kBossB[] = {{5, 6, 4, 4}, {3, 4, 5, 4}};

struct Profile {
    float bpmLo, bpmHi;
    const int8_t* mode;
    int rootLo, rootHi; // tonic MIDI range for the melody octave
    const Prog* progA;
    int progACount;
    const Prog* progB;
    int progBCount;
    Instr lead;
    Instr leadB;        // the B section's lead colour
    int avoid0, avoid1; // scale degrees the melody avoids off the beat (pentatonic flavour); -1 = none
    float restChance;   // per-beat chance of a rest in a motif
    bool sixteenths;    // motifs may use 16th-note cells
    int arpStyle;       // 0 none, 1 quarter-note arpeggio, 2 eighth-note arpeggio
    bool pad;
    int bassStyle;      // 0 none, 1 whole notes, 2 root-fifth, 3 driving eighths
    int kickHits, hatHits, shakerHits; // per 16 steps; 0 = none
    float echoMix;
    float gain;
};

const Profile& profileFor(Mood mood) {
    static const Profile kProfiles[kMoodCount] = {
        // Title: bright and welcoming.
        {100, 108, kIonian, 62, 67, kMajorA, 5, kMajorB, 4, Instr::Pluck, Instr::Bell, 3, 6, 0.10f, false, 2,
         false, 2, 4, 0, 5, 0.25f, 0.95f},
        // Meadow: easy-going pluck tune with a shaker.
        {88, 96, kIonian, 60, 65, kMajorA, 5, kMajorB, 4, Instr::Pluck, Instr::Lead, 3, 6, 0.18f, false, 1, false,
         2, 0, 0, 3, 0.25f, 0.9f},
        // Birch: airy lydian bells over a pad.
        {80, 88, kLydian, 62, 67, kMajorA, 5, kMajorB, 4, Instr::Bell, Instr::Pluck, -1, -1, 0.25f, false, 1, true,
         1, 0, 0, 0, 0.3f, 0.85f},
        // Cherry: slow koto-ish pluck, lots of echo.
        {72, 80, kIonian, 62, 67, kMajorA, 5, kMajorB, 4, Instr::Pluck, Instr::Bell, 3, 6, 0.28f, false, 2, true, 1,
         0, 0, 0, 0.38f, 0.85f},
        // Pine: dorian, woody and steady.
        {78, 86, kDorian, 57, 62, kMinorA, 4, kMinorB, 4, Instr::Lead, Instr::Pluck, 1, 5, 0.2f, false, 1, false, 2,
         0, 0, 2, 0.25f, 0.85f},
        // Snowlands: sparse lydian bells, no drums, big echo.
        {62, 70, kLydian, 64, 69, kMajorA, 5, kMajorB, 4, Instr::Bell, Instr::Bell, -1, -1, 0.38f, false, 0, true,
         1, 0, 0, 0, 0.42f, 0.8f},
        // Fall: aeolian, melancholy pluck.
        {68, 76, kAeolian, 57, 62, kMinorA, 4, kMinorB, 4, Instr::Pluck, Instr::Lead, 1, 5, 0.25f, false, 1, true, 1,
         0, 0, 0, 0.33f, 0.85f},
        // Night: slow minor lullaby, soft lead, pad, no drums.
        {58, 66, kAeolian, 57, 62, kMinorA, 4, kMinorB, 4, Instr::Lead, Instr::Bell, 1, 5, 0.35f, false, 0, true, 1,
         0, 0, 0, 0.35f, 0.75f},
        // Mine: phrygian, low pulse, sparse bells.
        {68, 76, kPhrygian, 55, 60, kMineA, 3, kMineB, 2, Instr::Bell, Instr::Lead, -1, -1, 0.4f, false, 1, true, 2,
         0, 0, 0, 0.4f, 0.8f},
        // Boss: driving harmonic minor.
        {136, 144, kHarmonicMinor, 57, 62, kBossA, 3, kBossB, 2, Instr::Lead, Instr::Lead, -1, -1, 0.05f, true, 2,
         false, 3, 4, 6, 0, 0.18f, 0.9f},
    };
    int i = static_cast<int>(mood);
    if (i < 0 || i >= kMoodCount) i = static_cast<int>(Mood::Meadow);
    return kProfiles[i];
}

// A 2-bar melodic cell: onsets on a 32-step (16th) grid, each with a
// scale-step move from the previous note.
struct Motif {
    struct Hit {
        uint8_t step;   // 0..31
        int8_t move;    // scale steps from the previous note
    };
    std::vector<Hit> hits;
};

// Beat rhythm cells on a 4-step grid (bit i = onset on 16th i).
constexpr uint8_t kCells8th[] = {0x1, 0x5, 0x1, 0x5, 0x9, 0x4};
constexpr uint8_t kCells16th[] = {0x1, 0x5, 0x7, 0xD, 0xF, 0x5};

Motif makeMotif(Rng& rng, const Profile& p, bool contrast) {
    Motif m;
    const int8_t kMoves[] = {-2, -1, -1, 0, 1, 1, 1, 2, 2, -3, 3, 4};
    for (int beat = 0; beat < 8; beat++) {
        uint8_t cell;
        if (beat == 0) {
            cell = 0x1; // always land on the downbeat
        } else if (beat == 7) {
            cell = 0x1; // a held last note: the motif breathes
        } else if (rng.nextFloat() < p.restChance) {
            cell = 0x0;
        } else if (p.sixteenths) {
            cell = kCells16th[rng.nextInt(sizeof(kCells16th))];
        } else {
            cell = kCells8th[rng.nextInt(sizeof(kCells8th))];
        }
        if (contrast && beat == 4 && cell == 0) cell = 0x1;
        for (int s = 0; s < 4; s++) {
            if (!(cell & (1 << s))) continue;
            Motif::Hit h;
            h.step = static_cast<uint8_t>(beat * 4 + s);
            h.move = m.hits.empty() ? 0 : kMoves[rng.nextInt(sizeof(kMoves))];
            if (contrast && h.move < 0 && rng.nextFloat() < 0.5f) h.move = static_cast<int8_t>(-h.move);
            m.hits.push_back(h);
        }
    }
    return m;
}

struct Composer {
    Song& song;
    const Profile& p;
    Rng rng;
    uint32_t step;

    Composer(Song& s, const Profile& prof, uint32_t seed) : song(s), p(prof), rng(seed), step(s.samplesPerStep) {}

    int degreeMidi(int degree, int octaveBase) const {
        int oct = degree >= 0 ? degree / 7 : -((-degree + 6) / 7);
        int d = degree - oct * 7;
        return octaveBase + oct * 12 + song.mode[d];
    }

    bool chordHas(int chord, int degree) const {
        int d = ((degree % 7) + 7) % 7;
        return d == chord % 7 || d == (chord + 2) % 7 || d == (chord + 4) % 7;
    }

    int snapToChord(int degree, int chord) const {
        for (int off = 0; off <= 3; off++) {
            if (chordHas(chord, degree - off)) return degree - off;
            if (chordHas(chord, degree + off)) return degree + off;
        }
        return degree;
    }

    void add(uint32_t barIndex, uint32_t stepInBar, uint32_t lenSteps, int midi, Instr instr, int vel,
             bool melody = false) {
        NoteEvent e;
        e.start = barIndex * song.samplesPerBar + stepInBar * step;
        uint32_t len = lenSteps * step;
        e.length = len > step / 4 ? len - step / 4 : len; // tiny gap: notes articulate
        e.midi = static_cast<uint8_t>(midi < 24 ? 24 : (midi > 100 ? 100 : midi));
        e.instr = instr;
        e.velocity = static_cast<uint8_t>(vel < 1 ? 1 : (vel > 127 ? 127 : vel));
        e.melody = melody;
        song.notes.push_back(e);
    }

    // Lays a motif over two bars. Returns the last degree played.
    // `cadence` >= 0 replaces the final note with a long chord tone.
    int playMotif(const Motif& m, uint32_t bar, int startDegree, Instr instr, int cadenceDegree) {
        int deg = startDegree;
        for (size_t i = 0; i < m.hits.size(); i++) {
            const Motif::Hit& h = m.hits[i];
            uint32_t b = bar + h.step / 16;
            uint32_t s = h.step % 16;
            int chord = song.barChord[b];
            deg += h.move;
            // Keep the line in a singable two-octave window.
            while (deg > 12) deg -= 2;
            while (deg < 0) deg += 2;
            bool strong = (s % 8) == 0;
            bool last = i + 1 == m.hits.size();
            if (last && cadenceDegree >= 0) {
                deg = snapToChord(cadenceDegree, chord);
            } else if (strong) {
                deg = snapToChord(deg, chord);
            } else {
                int d = ((deg % 7) + 7) % 7;
                if (d == p.avoid0 || d == p.avoid1) deg -= 1;
            }
            uint32_t next = last ? 32 : m.hits[i + 1].step;
            uint32_t len = next - h.step;
            if (len > 12) len = 12;
            int vel = strong ? 104 : 88;
            add(bar, h.step, len, degreeMidi(deg, song.keyRoot), instr, vel, true);
        }
        return deg;
    }

    void accompany(uint32_t bar, bool full) {
        int chord = song.barChord[bar];
        int bassBase = song.keyRoot - 24;
        int rootMidi = degreeMidi(chord, bassBase);
        while (rootMidi > 52) rootMidi -= 12;
        while (rootMidi < 36) rootMidi += 12;
        int fifthMidi = rootMidi + (song.mode[(chord + 4) % 7] - song.mode[chord % 7] + 12) % 12;

        switch (full ? p.bassStyle : (p.bassStyle ? 1 : 0)) {
        case 1:
            add(bar, 0, 16, rootMidi, Instr::Bass, 96);
            break;
        case 2:
            add(bar, 0, 6, rootMidi, Instr::Bass, 100);
            add(bar, 8, 6, fifthMidi, Instr::Bass, 88);
            if (rng.nextFloat() < 0.35f) add(bar, 14, 2, rootMidi + 12, Instr::Bass, 70);
            break;
        case 3:
            for (uint32_t s = 0; s < 16; s += 2) add(bar, s, 2, (s % 8 == 4) ? rootMidi + 12 : rootMidi, Instr::Bass, s % 4 ? 80 : 104);
            break;
        default:
            break;
        }

        int t0 = degreeMidi(chord, song.keyRoot - 12);
        int t1 = degreeMidi(chord + 2, song.keyRoot - 12);
        int t2 = degreeMidi(chord + 4, song.keyRoot - 12);
        if (p.pad) {
            add(bar, 0, 16, t0, Instr::Pad, 70);
            add(bar, 0, 16, t1, Instr::Pad, 64);
            add(bar, 0, 16, t2, Instr::Pad, 64);
        }
        if (p.arpStyle) {
            const int tones[4] = {t0, t1, t2, t1 + 12 > t2 ? t0 + 12 : t1 + 12};
            const int order[8] = {0, 1, 2, 3, 2, 1, 0, 1};
            uint32_t every = p.arpStyle == 1 ? 4 : 2;
            int k = 0;
            for (uint32_t s = 0; s < 16; s += every, k++) {
                add(bar, s, every, tones[order[k % 8]], p.lead == Instr::Pluck ? Instr::Bell : Instr::Pluck,
                    s % 8 == 0 ? 62 : 50);
            }
        }
        if (full) {
            auto kick = euclideanRhythm(16, p.kickHits);
            auto hat = euclideanRhythm(16, p.hatHits);
            auto shaker = euclideanRhythm(16, p.shakerHits);
            for (uint32_t s = 0; s < 16; s++) {
                if (p.kickHits && kick[s]) add(bar, s, 2, 36, Instr::Kick, s == 0 ? 110 : 90);
                // Hats sit on the off-beats: rotate by two 16ths.
                if (p.hatHits && hat[(s + 14) % 16]) add(bar, s, 1, 80, Instr::Hat, (s % 4 == 2) ? 90 : 60);
                if (p.shakerHits && shaker[(s + 15) % 16]) add(bar, s, 1, 80, Instr::Shaker, 70 + rng.nextInt(30));
            }
        }
    }
};

} // namespace

Song composeSong(Mood mood, uint32_t seed, uint32_t sampleRate) {
    const Profile& p = profileFor(mood);
    Song song;
    song.mood = mood;
    song.sampleRate = sampleRate ? sampleRate : 22050;
    Rng rng(seed ^ (static_cast<uint32_t>(mood) * 0x9E3779B1u) ^ 0x5bd1e995u);
    for (int i = 0; i < 3; i++) rng.next();

    song.bpm = p.bpmLo + (p.bpmHi - p.bpmLo) * rng.nextFloat();
    song.samplesPerStep = static_cast<uint32_t>(song.sampleRate * 60.0f / song.bpm / 4.0f);
    song.samplesPerBar = song.samplesPerStep * 16;
    song.keyRoot = p.rootLo + rng.nextInt(p.rootHi - p.rootLo + 1);
    std::memcpy(song.mode, p.mode, 7);
    song.echoMix = p.echoMix;
    song.gain = p.gain;

    const int8_t* progA = p.progA[rng.nextInt(p.progACount)];
    const int8_t* progB = p.progB[rng.nextInt(p.progBCount)];

    // Form: Intro(2) A(4) a(4) B(4) A(4) Outro(2) = 20 bars.
    const struct {
        char label;
        int bars;
    } kForm[] = {{'I', 2}, {'A', 4}, {'a', 4}, {'B', 4}, {'A', 4}, {'O', 2}};
    uint16_t bar = 0;
    for (const auto& f : kForm) {
        Section s;
        s.label = f.label;
        s.firstBar = bar;
        s.bars = static_cast<uint16_t>(f.bars);
        song.form.push_back(s);
        for (int i = 0; i < f.bars; i++) {
            int8_t chord;
            switch (f.label) {
            case 'I': chord = progA[i]; break;
            case 'B': chord = progB[i]; break;
            case 'O': chord = 0; break;
            case 'a': chord = (i == 3) ? 0 : progA[i]; break; // cadence home
            default: chord = progA[i]; break;
            }
            song.barChord.push_back(chord);
        }
        bar = static_cast<uint16_t>(bar + f.bars);
    }
    song.musicSamples = bar * song.samplesPerBar;
    song.totalSamples = song.musicSamples + song.sampleRate * 3; // ring-out + echo tail

    Composer c(song, p, rng.next());
    Motif motifA = makeMotif(c.rng, p, false);
    Motif motifB = makeMotif(c.rng, p, true);
    // The variation for the "a" answer: same rhythm, a few moves flipped.
    Motif motifA2 = motifA;
    for (size_t i = 1; i < motifA2.hits.size(); i++) {
        if (c.rng.nextFloat() < 0.35f) motifA2.hits[i].move = static_cast<int8_t>(-motifA2.hits[i].move);
    }

    const int startDeg = 7 + 2 * c.rng.nextInt(2); // the tonic or third, an octave up
    for (const Section& s : song.form) {
        uint32_t b0 = s.firstBar;
        switch (s.label) {
        case 'I':
            for (uint32_t i = 0; i < s.bars; i++) c.accompany(b0 + i, false);
            break;
        case 'A': {
            c.playMotif(motifA, b0, startDeg, p.lead, -1);
            c.playMotif(motifA, b0 + 2, startDeg, p.lead, song.barChord[b0 + 3] + 7);
            for (uint32_t i = 0; i < s.bars; i++) c.accompany(b0 + i, true);
            break;
        }
        case 'a':
            c.playMotif(motifA, b0, startDeg, p.lead, -1);
            c.playMotif(motifA2, b0 + 2, startDeg, p.lead, 7); // home to the tonic
            for (uint32_t i = 0; i < s.bars; i++) c.accompany(b0 + i, true);
            break;
        case 'B':
            c.playMotif(motifB, b0, startDeg + 2, p.leadB, -1);
            c.playMotif(motifB, b0 + 2, startDeg + 2, p.leadB, 11); // lean on the dominant
            for (uint32_t i = 0; i < s.bars; i++) c.accompany(b0 + i, true);
            break;
        case 'O':
            c.add(b0, 0, 28, c.degreeMidi(7, song.keyRoot), p.lead, 96, true);
            for (uint32_t i = 0; i < s.bars; i++) c.accompany(b0 + i, false);
            break;
        }
    }

    std::stable_sort(song.notes.begin(), song.notes.end(),
                     [](const NoteEvent& a, const NoteEvent& b) { return a.start < b.start; });
    return song;
}

bool isChordTone(const Song& song, int bar, int midi) {
    if (bar < 0 || bar >= static_cast<int>(song.barChord.size())) return false;
    int pc = ((midi - song.keyRoot) % 12 + 12) % 12;
    int chord = song.barChord[static_cast<size_t>(bar)];
    for (int k = 0; k < 3; k++) {
        if (song.mode[(chord + 2 * k) % 7] == pc) return true;
    }
    return false;
}

// --- SongPlayer --------------------------------------------------------------

namespace {

struct InstrDef {
    float a, d, s, r; // envelope
    float gain;
    float pan;
    float send;   // echo send
    float cutoff; // one-pole low-pass, Hz (0 = none)
};

const InstrDef& instrDef(Instr i) {
    static const InstrDef kDefs[static_cast<int>(Instr::Count)] = {
        /* Lead   */ {0.012f, 0.25f, 0.55f, 0.12f, 0.20f, -0.18f, 0.32f, 2600.0f},
        /* Pluck  */ {0.001f, 2.0f, 1.0f, 0.06f, 0.42f, 0.22f, 0.40f, 0.0f},
        /* Bass   */ {0.006f, 0.40f, 0.60f, 0.08f, 0.34f, 0.0f, 0.04f, 900.0f},
        /* Pad    */ {0.45f, 1.20f, 0.70f, 0.70f, 0.075f, 0.0f, 0.30f, 1500.0f},
        /* Bell   */ {0.002f, 0.9f, 0.0f, 0.35f, 0.17f, 0.12f, 0.45f, 0.0f},
        /* Kick   */ {0.001f, 0.12f, 0.0f, 0.05f, 0.42f, 0.0f, 0.0f, 0.0f},
        /* Hat    */ {0.001f, 0.025f, 0.0f, 0.02f, 0.07f, 0.30f, 0.05f, 0.0f},
        /* Shaker */ {0.008f, 0.045f, 0.0f, 0.03f, 0.06f, -0.30f, 0.05f, 0.0f},
    };
    return kDefs[static_cast<int>(i)];
}

} // namespace

SongPlayer::SongPlayer(uint32_t sampleRate) : sampleRate_(sampleRate ? sampleRate : 22050) {
    echoL_.assign(sampleRate_ * 3 / 4, 0.0f);
    echoR_.assign(sampleRate_ * 3 / 4, 0.0f);
    echoTone_[0].setCutoff(2200.0f, static_cast<float>(sampleRate_));
    echoTone_[1].setCutoff(2200.0f, static_cast<float>(sampleRate_));
}

void SongPlayer::start(const Song& song) {
    song_ = song;
    active_ = true;
    cursor_ = 0;
    nextEvent_ = 0;
    for (Voice& v : voices_) v.on = false;
    std::fill(echoL_.begin(), echoL_.end(), 0.0f);
    std::fill(echoR_.begin(), echoR_.end(), 0.0f);
    echoTone_[0].z = echoTone_[1].z = 0.0f;
    echoPos_ = 0;
    // Dotted-eighth echo: three 16ths.
    uint32_t len = song_.samplesPerStep * 3;
    echoLen_ = std::max<uint32_t>(1, std::min<uint32_t>(len, static_cast<uint32_t>(echoL_.size())));
}

void SongPlayer::startVoice(const NoteEvent& e, uint32_t index) {
    // Free voice, else the one furthest into its release, else the oldest.
    int pick = -1;
    for (int i = 0; i < kVoices; i++) {
        if (!voices_[i].on) {
            pick = i;
            break;
        }
    }
    if (pick < 0) {
        float lowest = 2.0f;
        for (int i = 0; i < kVoices; i++) {
            if (voices_[i].env.stage == synth::Adsr::Release && voices_[i].env.level < lowest) {
                lowest = voices_[i].env.level;
                pick = i;
            }
        }
    }
    if (pick < 0) {
        uint32_t oldest = 0;
        for (int i = 0; i < kVoices; i++) {
            if (voices_[i].age >= oldest) {
                oldest = voices_[i].age;
                pick = i;
            }
        }
    }
    Voice& v = voices_[pick];
    const InstrDef& d = instrDef(e.instr);
    const float sr = static_cast<float>(sampleRate_);
    v.on = true;
    v.instr = e.instr;
    v.age = 0;
    v.gate = e.length;
    v.freq = synth::midiToHz(e.midi);
    v.dt = v.freq / sr;
    v.phase = v.phase2 = v.modPhase = 0.0f;
    v.amp = d.gain * (static_cast<float>(e.velocity) / 127.0f) * song_.gain;
    v.send = d.send;
    v.noise = synth::Noise(0xA341316Cu ^ (index * 0x9E3779B1u));
    float pan = d.pan;
    if (e.instr == Instr::Bell || e.instr == Instr::Pluck) pan += (v.noise.next()) * 0.15f;
    synth::panGains(pan, v.gl, v.gr);
    v.env.set(d.a, d.d, d.s, d.r, sr);
    v.env.gateOn();
    v.lp.z = v.lp2.z = 0.0f;
    if (d.cutoff > 0.0f) {
        v.lp.setCutoff(d.cutoff, sr);
    } else {
        v.lp.a = 1.0f;
    }
    if (e.instr == Instr::Pad) v.lp2 = v.lp;
    if (e.instr == Instr::Bell) {
        v.k1 = 1.8f;
        v.k2 = std::exp(-6.0f / sr);
    }
    if (e.instr == Instr::Kick) {
        v.k1 = 110.0f;
        v.k2 = std::exp(-35.0f / sr);
    }
    if (e.instr == Instr::Hat) v.lp.setCutoff(6000.0f, sr);
    if (e.instr == Instr::Shaker) {
        v.lp.setCutoff(3000.0f, sr);
        v.lp2.setCutoff(8000.0f, sr);
    }
    if (e.instr == Instr::Pluck) {
        int len = static_cast<int>(sr / v.freq + 0.5f);
        if (len < 2) len = 2;
        if (len > kPluckLen) len = kPluckLen;
        v.pluckLen = len;
        v.pluckPos = 0;
        // Soft excitation: low-passed noise gives a rounder, harp-like tone
        // than raw white noise.
        float z = 0.0f;
        for (int i = 0; i < len; i++) {
            z += 0.5f * (v.noise.next() - z);
            v.pluck[i] = z;
        }
        float mean = 0.0f;
        for (int i = 0; i < len; i++) mean += v.pluck[i];
        mean /= static_cast<float>(len);
        for (int i = 0; i < len; i++) v.pluck[i] = (v.pluck[i] - mean) * 1.6f;
    }
}

void SongPlayer::renderVoice(Voice& v, float& l, float& r, float& sendL, float& sendR) {
    if (v.age == v.gate) v.env.gateOff();
    float env = v.env.next();
    float t = static_cast<float>(v.age) / static_cast<float>(sampleRate_);
    float x = 0.0f;
    switch (v.instr) {
    case Instr::Lead: {
        // Gentle delayed vibrato, then a softened 25% pulse.
        float vib = t > 0.18f ? synth::sine(t * 5.2f) * 0.0035f : 0.0f;
        x = synth::pulse(v.phase, v.dt * (1.0f + vib), 0.25f);
        x = v.lp.lp(x);
        break;
    }
    case Instr::Pluck: {
        int i = v.pluckPos;
        int j = (i + 1 == v.pluckLen) ? 0 : i + 1;
        x = v.pluck[i];
        v.pluck[i] = (v.pluck[i] + v.pluck[j]) * 0.4985f; // Karplus-Strong decay
        v.pluckPos = j;
        break;
    }
    case Instr::Bass:
        x = v.lp.lp(synth::triangle(v.phase, v.dt));
        break;
    case Instr::Pad: {
        // Wide pad: two detuned, filtered triangles leaning to opposite
        // sides, so the chord shimmers slowly across the stereo field.
        float a = v.lp.lp(synth::triangle(v.phase, v.dt * 1.0025f));
        float b = v.lp2.lp(synth::triangle(v.phase2, v.dt * 0.9975f));
        float e = env * v.amp;
        l += (a * 0.65f + b * 0.35f) * e;
        r += (a * 0.35f + b * 0.65f) * e;
        sendL += a * e * v.send * 0.5f;
        sendR += b * e * v.send * 0.5f;
        v.age++;
        if (v.env.done()) v.on = false;
        return;
    }
    case Instr::Bell: {
        // Two-operator FM: a 3.5x modulator whose index dies away fast
        // gives the strike; the carrier rings on.
        float index = v.k1 + 0.15f;
        v.k1 *= v.k2;
        float mod = synth::sine(v.modPhase) * index;
        v.modPhase += v.dt * 3.5f;
        if (v.modPhase >= 1.0f) v.modPhase -= 1.0f;
        x = synth::sine(v.phase + mod * 0.159f);
        v.phase += v.dt;
        if (v.phase >= 1.0f) v.phase -= 1.0f;
        break;
    }
    case Instr::Kick: {
        // Pitch drops from ~160Hz to 48Hz: a soft, round thump.
        float f = 48.0f + v.k1;
        v.k1 *= v.k2;
        x = synth::sine(v.phase);
        v.phase += f / static_cast<float>(sampleRate_);
        if (v.phase >= 1.0f) v.phase -= 1.0f;
        break;
    }
    case Instr::Hat:
        x = v.lp.hp(v.noise.next());
        break;
    case Instr::Shaker:
        x = v.lp2.lp(v.lp.hp(v.noise.next()));
        break;
    default:
        break;
    }
    float y = x * env * v.amp;
    l += y * v.gl;
    r += y * v.gr;
    sendL += y * v.send * v.gl;
    sendR += y * v.send * v.gr;
    v.age++;
    if (v.env.done() && v.age > 1) v.on = false;
}

void SongPlayer::render(float* lr, uint32_t frames) {
    if (!active_) {
        std::memset(lr, 0, sizeof(float) * 2 * frames);
        return;
    }
    const float fb = 0.38f;
    const float wet = song_.echoMix;
    for (uint32_t k = 0; k < frames; k++) {
        while (nextEvent_ < song_.notes.size() && song_.notes[nextEvent_].start <= cursor_) {
            startVoice(song_.notes[nextEvent_], static_cast<uint32_t>(nextEvent_));
            nextEvent_++;
        }
        float l = 0.0f, r = 0.0f, sl = 0.0f, sr = 0.0f;
        for (Voice& v : voices_) {
            if (v.on) renderVoice(v, l, r, sl, sr);
        }
        // Ping-pong echo: each side's tap feeds the other, low-passed so
        // repeats get darker as they fade.
        float dl = echoL_[echoPos_];
        float dr = echoR_[echoPos_];
        echoL_[echoPos_] = sl + echoTone_[0].lp(dr) * fb;
        echoR_[echoPos_] = sr + echoTone_[1].lp(dl) * fb;
        if (++echoPos_ >= echoLen_) echoPos_ = 0;
        lr[2 * k] = l + dl * wet;
        lr[2 * k + 1] = r + dr * wet;
        if (cursor_ < song_.totalSamples) cursor_++;
    }
}

// --- MusicDirector -----------------------------------------------------------

namespace {

bool urgent(Mood m) { return m == Mood::Boss || m == Mood::Mine || m == Mood::Title; }

uint32_t mix32(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x85EBCA6Bu ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    return h;
}

} // namespace

MusicDirector::MusicDirector(uint32_t sampleRate, uint32_t seed)
    : sampleRate_(sampleRate ? sampleRate : 22050), seed_(seed), slots_{SongPlayer(sampleRate_), SongPlayer(sampleRate_)} {}

void MusicDirector::setGapRange(float minSeconds, float maxSeconds) {
    gapMin_ = minSeconds < 0.0f ? 0.0f : minSeconds;
    gapMax_ = maxSeconds < gapMin_ ? gapMin_ : maxSeconds;
}

uint32_t MusicDirector::gapFor(Mood mood) {
    if (mood == Mood::Boss) return sampleRate_ / 2; // boss music never stops
    if (mood == Mood::Title) return sampleRate_ * 4;
    Rng rng(mix32(seed_, pieces_ * 7919u + 17u));
    float sec = gapMin_ + (gapMax_ - gapMin_) * rng.nextFloat();
    if (mood == Mood::Mine) sec *= 0.6f; // the mine is quieter without it
    return static_cast<uint32_t>(sec * static_cast<float>(sampleRate_));
}

bool MusicDirector::crossfading() const {
    return pending_ || (gain_[0] != target_[0]) || (gain_[1] != target_[1]) ||
           (slots_[0].active() && slots_[1].active());
}

void MusicDirector::startPiece(float fadeInSeconds) {
    int slot = slots_[current_].active() && !slots_[current_].finished() ? 1 - current_ : current_;
    uint32_t pieceSeed = mix32(seed_, pieces_ * 2654435761u + static_cast<uint32_t>(mood_));
    slots_[slot].start(composeSong(mood_, pieceSeed, sampleRate_));
    pieces_++;
    current_ = slot;
    target_[slot] = 1.0f;
    if (fadeInSeconds <= 0.0f) {
        gain_[slot] = 1.0f;
        step_[slot] = 0.0f;
    } else {
        gain_[slot] = 0.0f;
        step_[slot] = 1.0f / (fadeInSeconds * static_cast<float>(sampleRate_));
    }
    state_ = State::Playing;
}

void MusicDirector::setMood(Mood mood) {
    if (moodSet_ && mood == mood_ && state_ != State::Stopped) return;
    bool changed = !moodSet_ || mood != mood_;
    mood_ = mood;
    moodSet_ = true;
    switch (state_) {
    case State::Stopped:
        pending_ = false;
        startPiece(0.4f);
        break;
    case State::Gap:
        if (changed) {
            uint32_t cap = urgent(mood) ? sampleRate_ : sampleRate_ * 12;
            if (gapRemaining_ > cap) gapRemaining_ = cap;
        }
        break;
    case State::Playing:
        if (!changed) break;
        // Crossfade: the old piece fades out over 3s; the new one starts
        // a second in and fades up over 2s.
        target_[current_] = 0.0f;
        step_[current_] = 1.0f / (3.0f * static_cast<float>(sampleRate_));
        pending_ = true;
        pendingStart_ = sampleRate_;
        break;
    }
}

void MusicDirector::stop(float fadeSeconds) {
    float s = fadeSeconds > 0.01f ? fadeSeconds : 0.01f;
    for (int i = 0; i < 2; i++) {
        target_[i] = 0.0f;
        step_[i] = 1.0f / (s * static_cast<float>(sampleRate_));
    }
    pending_ = false;
    state_ = State::Stopped;
}

void MusicDirector::tick() {
    if (pending_) {
        if (pendingStart_ > kTick) {
            pendingStart_ -= kTick;
        } else {
            pending_ = false;
            startPiece(2.0f);
        }
    }
    for (int i = 0; i < 2; i++) {
        if (slots_[i].active() && target_[i] <= 0.0f && gain_[i] <= 0.0f) slots_[i].clear();
    }
    switch (state_) {
    case State::Playing:
        if (!pending_ && slots_[current_].finished()) {
            slots_[current_].clear();
            state_ = State::Gap;
            gapRemaining_ = gapFor(mood_);
        }
        break;
    case State::Gap:
        if (gapRemaining_ > kTick) {
            gapRemaining_ -= kTick;
        } else {
            gapRemaining_ = 0;
            startPiece(0.0f);
        }
        break;
    case State::Stopped:
        break;
    }
}

void MusicDirector::render(float* lr, uint32_t frames) {
    while (frames > 0) {
        if (tickPos_ == 0) tick();
        uint32_t n = kTick - tickPos_;
        if (n > frames) n = frames;
        std::memset(lr, 0, sizeof(float) * 2 * n);
        for (int i = 0; i < 2; i++) {
            if (!slots_[i].active()) continue;
            slots_[i].render(scratch_, n);
            float g = gain_[i];
            const float t = target_[i];
            for (uint32_t k = 0; k < n; k++) {
                if (g < t) {
                    g += step_[i];
                    if (g > t) g = t;
                } else if (g > t) {
                    g -= step_[i];
                    if (g < t) g = t;
                }
                lr[2 * k] += scratch_[2 * k] * g;
                lr[2 * k + 1] += scratch_[2 * k + 1] * g;
            }
            gain_[i] = g;
        }
        lr += 2 * n;
        frames -= n;
        tickPos_ = (tickPos_ + n) % kTick;
    }
}

} // namespace core
