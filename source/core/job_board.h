#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

// The clones' job board: what lets a town's worth of clones share work
// instead of each one scanning the map and all of them walking to the
// same tree.
//
// - Shared scans. Each (chunk, task) pair is scanned at most once per
//   kJobBoardTtl seconds; every clone of that trade whose patch overlaps
//   the chunk reads the same list. Fifty lumberjacks in one forest cost
//   one scan, not fifty.
// - Claims. A clone claims the tile it heads for; no other clone picks a
//   claimed tile, so a crew spreads out over the work.
// - A scan budget. Live play only scans a few chunks per frame, so a
//   city's worth of clones waking up at once can't hitch the game.
//
// Lists can go stale (the job got done, the player chopped the tree):
// whoever reads one re-checks the live tile before taking the job. New
// work shows up at the next rescan, within kJobBoardTtl.
//
// Pure bookkeeping: what counts as a job is core/clone_brain's call, and
// the scene does the scanning, walking and acting.

namespace core {

constexpr double kJobBoardTtl = 1.0;  // seconds a chunk's job list stays fresh
constexpr int kJobBoardScanBudget = 8; // chunk scans per frame in live play

struct JobSpot {
    int32_t x = 0;
    int32_t y = 0;
    uint8_t biome = 0; // biomeAt(x, y), cached so re-checks skip the noise
};

class JobBoard {
public:
    static uint64_t tileKey(int32_t x, int32_t y) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(y);
    }

    // --- Claims ------------------------------------------------------------
    // Claim (x, y) for clone `who`. False if another clone holds it.
    bool claim(int32_t x, int32_t y, uint32_t who);
    // Drop `who`'s claim on (x, y) (no-op if it isn't theirs).
    void release(int32_t x, int32_t y, uint32_t who);
    bool takenByOther(int32_t x, int32_t y, uint32_t who) const;
    size_t claimCount() const { return claims_.size(); }
    // Clone indices shift when the list changes; start claims over.
    void clearClaims() { claims_.clear(); }

    // --- Shared scans ------------------------------------------------------
    // The job list for (chunk, task) if it was scanned within the TTL,
    // else nullptr (time to rescan and store()).
    const std::vector<JobSpot>* cached(int32_t cx, int32_t cy, uint8_t task, double now) const;
    void store(int32_t cx, int32_t cy, uint8_t task, double now, std::vector<JobSpot> jobs);
    // Everything stale at once (e.g. skill levels changed what counts).
    void invalidate() { scans_.clear(); }
    size_t cachedCount() const { return scans_.size(); }

    // --- Scan budget -------------------------------------------------------
    // Live play: allow `budget` chunk scans until the next beginFrame.
    // Catch-up passes a huge budget (it runs once, on return).
    void beginFrame(int budget) { budget_ = budget; }
    bool takeScan() {
        if (budget_ <= 0) return false;
        budget_--;
        return true;
    }

private:
    struct Scan {
        double at = 0.0;
        std::vector<JobSpot> jobs;
    };
    static uint64_t scanKey(int32_t cx, int32_t cy, uint8_t task) {
        // 28 bits per chunk axis (worlds are far smaller), 8 for the task.
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx) & 0x0FFFFFFFu) << 36) |
               (static_cast<uint64_t>(static_cast<uint32_t>(cy) & 0x0FFFFFFFu) << 8) | task;
    }
    std::unordered_map<uint64_t, uint32_t> claims_;
    std::unordered_map<uint64_t, Scan> scans_;
    int budget_ = 1 << 30;
};

} // namespace core
