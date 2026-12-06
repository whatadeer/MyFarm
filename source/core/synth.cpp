#include "core/synth.h"

namespace core {
namespace synth {

namespace {

constexpr int kTableSize = 1024;

struct SineTable {
    float v[kTableSize + 1];
    SineTable() {
        for (int i = 0; i <= kTableSize; i++) v[i] = std::sin(kTwoPi * static_cast<float>(i) / kTableSize);
    }
};

// Built during static initialisation, before any audio thread exists.
const SineTable gSine;

} // namespace

float sine(float phase) {
    phase -= std::floor(phase);
    float x = phase * kTableSize;
    int i = static_cast<int>(x);
    if (i >= kTableSize) i = kTableSize - 1;
    float f = x - static_cast<float>(i);
    return gSine.v[i] + (gSine.v[i + 1] - gSine.v[i]) * f;
}

} // namespace synth
} // namespace core
