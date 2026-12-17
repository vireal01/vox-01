#pragma once
#include <cstdint>

namespace musical_clock {
// Fixed-point sample clock: fractional beats are retained indefinitely.
class Clock {
public:
    bool advance(int bpm) {
        phase_ += static_cast<std::uint32_t>(bpm);
        if (phase_ >= 960000) { phase_ -= 960000; return true; }
        return false;
    }
private:
    std::uint32_t phase_ = 0;
};
}
