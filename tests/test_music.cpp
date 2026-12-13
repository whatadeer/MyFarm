// Host-native tests for source/core/music.h: the Euclidean rhythm helper,
// the Rng, the composer (form, harmony, determinism), the SongPlayer
// renderer and the sparse-playback MusicDirector.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/music.h"
#include "minitest.h"

using namespace core;

static void test_euclidean_edge_cases() {
    // hits <= 0 -> nothing.
    auto none = euclideanRhythm(8, 0);
    CHECK(none.size() == 8);
    for (bool b : none) CHECK(!b);

    auto negative = euclideanRhythm(8, -3);
    for (bool b : negative) CHECK(!b);

    // hits >= steps -> everything.
    auto full = euclideanRhythm(8, 8);
    for (bool b : full) CHECK(b);
    auto overfull = euclideanRhythm(8, 99);
    for (bool b : overfull) CHECK(b);

    // steps <= 0 -> empty, doesn't crash.
    CHECK(euclideanRhythm(0, 3).empty());
}

static void test_euclidean_hit_count_and_spread() {
    // Exactly `hits` true slots, and no gap between consecutive hits (with
    // wraparound) more than double the smallest gap - "evenly spread", not
    // clumped at one end.
    for (int hits = 1; hits < 8; hits++) {
        auto pattern = euclideanRhythm(8, hits);
        int count = 0;
        std::vector<int> positions;
        for (int i = 0; i < 8; i++) {
            if (pattern[static_cast<size_t>(i)]) {
                count++;
                positions.push_back(i);
            }
        }
        CHECK(count == hits);

        if (positions.size() >= 2) {
            int minGap = 999, maxGap = 0;
            for (size_t i = 0; i < positions.size(); i++) {
                int next = positions[(i + 1) % positions.size()];
                int gap = next - positions[i];
                if (gap <= 0) gap += 8;
                minGap = std::min(minGap, gap);
                maxGap = std::max(maxGap, gap);
            }
            CHECK(maxGap <= minGap * 2);
        }
    }
}

static void test_euclidean_deterministic() {
    CHECK(euclideanRhythm(16, 5) == euclideanRhythm(16, 5));
}

static void test_rng_deterministic_and_ranged() {
    Rng a(1234);
    Rng b(1234);
    for (int i = 0; i < 50; i++) {
        CHECK(a.next() == b.next());
    }

    Rng r(777);
    bool sawNonZeroFloat = false;
    for (int i = 0; i < 200; i++) {
        float f = r.nextFloat();
        CHECK(f >= 0.0f && f < 1.0f);
        if (f > 0.0f) sawNonZeroFloat = true;

        int n = r.nextInt(7);
        CHECK(n >= 0 && n < 7);
    }
    CHECK(sawNonZeroFloat);

    // Seed 0 is xorshift's fixed point - must be nudged off it rather than
    // producing an all-zero stream.
    Rng zero(0);
    CHECK(zero.next() != 0u);
}

static bool sameNotes(const Song& a, const Song& b) {
    if (a.notes.size() != b.notes.size()) return false;
    for (size_t i = 0; i < a.notes.size(); i++) {
        const NoteEvent& x = a.notes[i];
        const NoteEvent& y = b.notes[i];
        if (x.start != y.start || x.length != y.length || x.midi != y.midi || x.instr != y.instr ||
            x.velocity != y.velocity)
            return false;
    }
    return true;
}

// Melody notes of a section as (offset from section start, midi).
static std::vector<std::pair<uint32_t, int>> melodyOf(const Song& s, const Section& sec, uint32_t bars) {
    std::vector<std::pair<uint32_t, int>> out;
    uint32_t a = sec.firstBar * s.samplesPerBar;
    uint32_t b = a + bars * s.samplesPerBar;
    for (const NoteEvent& n : s.notes) {
        if (n.melody && n.start >= a && n.start < b) out.push_back({n.start - a, n.midi});
    }
    return out;
}

static void test_compose_deterministic() {
    for (int m = 0; m < kMoodCount; m++) {
        Song a = composeSong(static_cast<Mood>(m), 42, 22050);
        Song b = composeSong(static_cast<Mood>(m), 42, 22050);
        CHECK(sameNotes(a, b));
        CHECK(a.bpm == b.bpm);
        CHECK(a.keyRoot == b.keyRoot);
    }
    Song x = composeSong(Mood::Meadow, 1, 22050);
    Song y = composeSong(Mood::Meadow, 2, 22050);
    Song z = composeSong(Mood::Meadow, 3, 22050);
    CHECK(!sameNotes(x, y) || !sameNotes(y, z));
}

static void test_form_is_aaba_with_repeating_motif() {
    for (uint32_t seed = 1; seed <= 20; seed++) {
        for (int m = 0; m < kMoodCount; m++) {
            Song s = composeSong(static_cast<Mood>(m), seed, 22050);
            CHECK(s.form.size() == 6);
            if (s.form.size() != 6) continue;
            const char* want = "IAaBAO";
            for (int i = 0; i < 6; i++) CHECK(s.form[static_cast<size_t>(i)].label == want[i]);
            CHECK(s.barChord.size() == 20);
            CHECK(s.musicSamples == 20 * s.samplesPerBar);
            // The closing A is the opening A, note for note.
            auto a1 = melodyOf(s, s.form[1], 4);
            auto a2 = melodyOf(s, s.form[4], 4);
            CHECK(!a1.empty());
            CHECK(a1 == a2);
            // The answer ('a') opens with the same two bars as A.
            CHECK(melodyOf(s, s.form[1], 2) == melodyOf(s, s.form[2], 2));
            // ...and B is different material.
            CHECK(melodyOf(s, s.form[3], 4) != a1);
            // The answer cadences home: its last bar is the tonic chord.
            CHECK(s.barChord[s.form[2].firstBar + 3] == 0);
            CHECK(s.barChord.back() == 0);
            // Within one A, bars 1-2 and 3-4 share the motif's rhythm.
            auto h1 = melodyOf(s, s.form[1], 2);
            std::vector<uint32_t> r1, r2;
            for (auto& n : h1) r1.push_back(n.first);
            Section second = s.form[1];
            second.firstBar = static_cast<uint16_t>(second.firstBar + 2);
            for (auto& n : melodyOf(s, second, 2)) r2.push_back(n.first);
            CHECK(r1 == r2);
        }
    }
}

static void test_strong_beats_land_on_chord_tones() {
    for (uint32_t seed = 1; seed <= 25; seed++) {
        for (int m = 0; m < kMoodCount; m++) {
            Song s = composeSong(static_cast<Mood>(m), seed, 22050);
            for (const NoteEvent& n : s.notes) {
                if (!n.melody) continue;
                uint32_t inBar = n.start % s.samplesPerBar;
                if (inBar % (8 * s.samplesPerStep) != 0) continue; // beats 1 and 3
                int bar = static_cast<int>(n.start / s.samplesPerBar);
                CHECK(isChordTone(s, bar, n.midi));
            }
        }
    }
}

static void test_notes_in_bounds() {
    for (int m = 0; m < kMoodCount; m++) {
        Song s = composeSong(static_cast<Mood>(m), 99, 22050);
        CHECK(!s.notes.empty());
        for (size_t i = 0; i < s.notes.size(); i++) {
            const NoteEvent& n = s.notes[i];
            CHECK(n.start + n.length <= s.musicSamples + s.samplesPerBar);
            CHECK(n.midi >= 24 && n.midi <= 100);
            CHECK(n.velocity >= 1 && n.velocity <= 127);
            if (i) CHECK(s.notes[i - 1].start <= n.start); // sorted
        }
        CHECK(s.totalSamples > s.musicSamples);
        // A piece runs 30-90 seconds.
        float secs = static_cast<float>(s.musicSamples) / 22050.0f;
        CHECK(secs > 25.0f && secs < 90.0f);
    }
}

static void test_moods_have_distinct_character() {
    Song boss = composeSong(Mood::Boss, 5, 22050);
    Song night = composeSong(Mood::Night, 5, 22050);
    Song snow = composeSong(Mood::Snow, 5, 22050);
    CHECK(boss.bpm > night.bpm + 50.0f);
    auto count = [](const Song& s, Instr i) {
        int n = 0;
        for (const NoteEvent& e : s.notes) n += e.instr == i ? 1 : 0;
        return n;
    };
    CHECK(count(boss, Instr::Kick) > 0);
    CHECK(count(night, Instr::Kick) == 0);
    CHECK(count(snow, Instr::Kick) == 0);
    CHECK(count(night, Instr::Pad) > 0);
    // The aliases the scenes use still name real moods.
    CHECK(Mood::Calm == Mood::Meadow);
    CHECK(Mood::Spooky == Mood::Night);
    CHECK(std::strcmp(moodName(Mood::Snow), "snow") == 0);
}

static void test_render_is_chunk_independent_and_sane() {
    Song s = composeSong(Mood::Cherry, 7, 11025);
    const uint32_t frames = 11025 * 6;
    SongPlayer one(11025), many(11025);
    one.start(s);
    many.start(s);
    std::vector<float> a(2 * frames), b(2 * frames);
    one.render(a.data(), frames);
    uint32_t done = 0, chunk = 1;
    while (done < frames) {
        uint32_t n = std::min(chunk, frames - done);
        many.render(b.data() + 2 * done, n);
        done += n;
        chunk = chunk * 3 % 701 + 1; // odd, varying chunk sizes
    }
    CHECK(a == b);
    float peak = 0.0f;
    double energy = 0.0;
    for (float v : a) {
        peak = std::max(peak, std::fabs(v));
        energy += v * v;
    }
    CHECK(peak < 1.2f);       // no runaway (the mixer's limiter handles the rest)
    CHECK(energy > 1.0);      // and not silent
    bool stereo = false;
    for (uint32_t i = 0; i < frames; i++) stereo = stereo || std::fabs(a[2 * i] - a[2 * i + 1]) > 1e-3f;
    CHECK(stereo);
}

static void test_player_finishes() {
    Song s = composeSong(Mood::Title, 3, 8000);
    SongPlayer p(8000);
    p.start(s);
    std::vector<float> buf(2 * 4096);
    uint32_t total = 0;
    while (!p.finished() && total < s.totalSamples + 10000) {
        p.render(buf.data(), 4096);
        total += 4096;
    }
    CHECK(p.finished());
    CHECK(total >= s.totalSamples);
}

static void renderSeconds(MusicDirector& d, float seconds, uint32_t sr) {
    std::vector<float> buf(2 * 2048);
    uint32_t left = static_cast<uint32_t>(seconds * sr);
    while (left) {
        uint32_t n = std::min<uint32_t>(left, 2048);
        d.render(buf.data(), n);
        left -= n;
    }
}

static void test_director_plays_then_rests() {
    const uint32_t sr = 8000;
    MusicDirector d(sr, 11);
    CHECK(d.state() == MusicDirector::State::Stopped);
    d.setMood(Mood::Meadow);
    CHECK(d.state() == MusicDirector::State::Playing);
    CHECK(d.piecesStarted() == 1);
    float pieceSecs = static_cast<float>(d.currentPlayer().song().totalSamples) / sr;
    renderSeconds(d, pieceSecs + 0.5f, sr);
    CHECK(d.state() == MusicDirector::State::Gap);
    CHECK(d.gapRemainingSeconds() >= 59.0f && d.gapRemainingSeconds() <= 180.0f);
    // Silence really is silent.
    std::vector<float> buf(2 * 512);
    d.render(buf.data(), 512);
    float peak = 0.0f;
    for (float v : buf) peak = std::max(peak, std::fabs(v));
    CHECK(peak < 1e-4f);
    renderSeconds(d, d.gapRemainingSeconds() + 0.5f, sr);
    CHECK(d.state() == MusicDirector::State::Playing);
    CHECK(d.piecesStarted() == 2);
}

static void test_director_gaps_vary_within_range() {
    const uint32_t sr = 8000;
    MusicDirector d(sr, 5);
    d.setGapRange(1.0f, 3.0f);
    d.setMood(Mood::Pine);
    for (int i = 0; i < 3; i++) {
        float pieceSecs = static_cast<float>(d.currentPlayer().song().totalSamples) / sr;
        renderSeconds(d, pieceSecs + 0.1f, sr);
        CHECK(d.state() == MusicDirector::State::Gap);
        CHECK(d.gapRemainingSeconds() >= 0.8f && d.gapRemainingSeconds() <= 3.0f);
        renderSeconds(d, d.gapRemainingSeconds() + 0.1f, sr);
        CHECK(d.state() == MusicDirector::State::Playing);
    }
}

static void test_director_crossfades_on_mood_change() {
    const uint32_t sr = 8000;
    MusicDirector d(sr, 21);
    d.setMood(Mood::Meadow);
    renderSeconds(d, 5.0f, sr);
    d.setMood(Mood::Meadow); // same mood: nothing happens
    CHECK(!d.crossfading());
    d.setMood(Mood::Night);
    CHECK(d.crossfading());
    renderSeconds(d, 1.5f, sr);
    CHECK(d.currentPlayer().song().mood == Mood::Night); // new piece already in
    renderSeconds(d, 3.0f, sr);
    CHECK(!d.crossfading());
    CHECK(d.piecesStarted() == 2);
}

static void test_director_mood_change_in_gap_and_boss() {
    const uint32_t sr = 8000;
    MusicDirector d(sr, 3);
    d.setMood(Mood::Birch);
    renderSeconds(d, static_cast<float>(d.currentPlayer().song().totalSamples) / sr + 0.2f, sr);
    CHECK(d.state() == MusicDirector::State::Gap);
    d.setMood(Mood::Boss); // urgent: within a second
    CHECK(d.gapRemainingSeconds() <= 1.0f);
    renderSeconds(d, 1.1f, sr);
    CHECK(d.state() == MusicDirector::State::Playing);
    CHECK(d.currentPlayer().song().mood == Mood::Boss);
    // Boss music barely pauses between pieces.
    renderSeconds(d, static_cast<float>(d.currentPlayer().song().totalSamples) / sr + 0.05f, sr);
    CHECK(d.state() == MusicDirector::State::Gap);
    CHECK(d.gapRemainingSeconds() <= 0.6f);
    d.stop(0.5f);
    CHECK(d.state() == MusicDirector::State::Stopped);
}

static void test_director_deterministic() {
    const uint32_t sr = 8000;
    MusicDirector a(sr, 77), b(sr, 77);
    a.setMood(Mood::Fall);
    b.setMood(Mood::Fall);
    std::vector<float> x(2 * 3000), y(2 * 3000);
    for (int i = 0; i < 10; i++) {
        a.render(x.data(), 3000);
        b.render(y.data(), 1000);
        b.render(y.data() + 2000, 2000);
        CHECK(x == y);
    }
}

int main() {
    printf("test_music:\n");
    RUN(test_euclidean_edge_cases);
    RUN(test_euclidean_hit_count_and_spread);
    RUN(test_euclidean_deterministic);
    RUN(test_rng_deterministic_and_ranged);
    RUN(test_compose_deterministic);
    RUN(test_form_is_aaba_with_repeating_motif);
    RUN(test_strong_beats_land_on_chord_tones);
    RUN(test_notes_in_bounds);
    RUN(test_moods_have_distinct_character);
    RUN(test_render_is_chunk_independent_and_sane);
    RUN(test_player_finishes);
    RUN(test_director_plays_then_rests);
    RUN(test_director_gaps_vary_within_range);
    RUN(test_director_crossfades_on_mood_change);
    RUN(test_director_mood_change_in_gap_and_boss);
    RUN(test_director_deterministic);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
