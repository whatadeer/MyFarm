#include "core/job_board.h"

namespace core {

bool JobBoard::claim(int32_t x, int32_t y, uint32_t who) {
    auto [it, inserted] = claims_.try_emplace(tileKey(x, y), who);
    return inserted || it->second == who;
}

void JobBoard::release(int32_t x, int32_t y, uint32_t who) {
    auto it = claims_.find(tileKey(x, y));
    if (it != claims_.end() && it->second == who) claims_.erase(it);
}

bool JobBoard::takenByOther(int32_t x, int32_t y, uint32_t who) const {
    auto it = claims_.find(tileKey(x, y));
    return it != claims_.end() && it->second != who;
}

const std::vector<JobSpot>* JobBoard::cached(int32_t cx, int32_t cy, uint8_t task, double now) const {
    auto it = scans_.find(scanKey(cx, cy, task));
    if (it == scans_.end()) return nullptr;
    if (now - it->second.at >= kJobBoardTtl || now < it->second.at) return nullptr;
    return &it->second.jobs;
}

void JobBoard::store(int32_t cx, int32_t cy, uint8_t task, double now, std::vector<JobSpot> jobs) {
    Scan& s = scans_[scanKey(cx, cy, task)];
    s.at = now;
    s.jobs = std::move(jobs);
}

} // namespace core
