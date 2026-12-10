// Host-native tests for source/core/clock.h (the Bed's persistent clock
// offset) and source/core/growth_timer.h (the shared real-time formula
// behind crops, regrowth, respawns and animal produce).
#include "core/clock.h"
#include "core/growth_timer.h"
#include "minitest.h"

#include <ctime>

using namespace core;

static void test_elapsed_clamps_backwards_clock() {
    CHECK(elapsedSeconds(1000, 1000) == 0);
    CHECK(elapsedSeconds(1000, 1250) == 250);
    // A system clock that moved backwards never yields negative time.
    CHECK(elapsedSeconds(1000, 400) == 0);
}

static void test_stage_from_elapsed_boundaries_and_cap() {
    // 4 stages, 60s each: stage changes exactly on the boundary.
    CHECK(stageFromElapsed(0, 0, 60, 4) == 0);
    CHECK(stageFromElapsed(0, 59, 60, 4) == 0);
    CHECK(stageFromElapsed(0, 60, 60, 4) == 1);
    CHECK(stageFromElapsed(0, 179, 60, 4) == 2);
    CHECK(stageFromElapsed(0, 180, 60, 4) == 3);
    // A long absence caps at the last stage instead of overshooting.
    CHECK(stageFromElapsed(0, 1000000, 60, 4) == 3);
    // Clock moved backwards: still stage 0.
    CHECK(stageFromElapsed(500, 100, 60, 4) == 0);
    // 64-bit timestamps far past 2038 don't overflow the stage math.
    const int64_t y2100 = 4102444800LL;
    CHECK(stageFromElapsed(y2100, y2100 + 121, 60, 4) == 2);
}

static void test_elapsed_at_least() {
    CHECK(!elapsedAtLeast(100, 199, 100));
    CHECK(elapsedAtLeast(100, 200, 100));
    CHECK(elapsedAtLeast(100, 5000, 100));
    CHECK(!elapsedAtLeast(100, 50, 100));
    CHECK(elapsedAtLeast(100, 100, 0));
}

static void test_clock_offset_applies_to_now() {
    setClockOffset(0);
    CHECK(clockOffset() == 0);
    int64_t before = static_cast<int64_t>(std::time(nullptr));
    int64_t now = nowSeconds();
    int64_t after = static_cast<int64_t>(std::time(nullptr));
    CHECK(now >= before && now <= after);

    // Sleeping 8 hours pushes "now" forward by exactly the offset.
    const int64_t eightHours = 8 * 3600;
    setClockOffset(eightHours);
    CHECK(clockOffset() == eightHours);
    before = static_cast<int64_t>(std::time(nullptr));
    now = nowSeconds();
    after = static_cast<int64_t>(std::time(nullptr));
    CHECK(now >= before + eightHours && now <= after + eightHours);

    setClockOffset(0);
    CHECK(clockOffset() == 0);
}

int main() {
    printf("test_clock:\n");
    RUN(test_elapsed_clamps_backwards_clock);
    RUN(test_stage_from_elapsed_boundaries_and_cap);
    RUN(test_elapsed_at_least);
    RUN(test_clock_offset_applies_to_now);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
