#pragma once
#include <cstdint>

namespace musical_clock {
// Integrate tempo against monotonic microseconds, retaining fractional phase.
class Clock {
public:
    explicit Clock(std::uint64_t now_us) : last_us_(now_us) {}
    std::uint64_t advance(std::uint64_t now_us, unsigned bpm) {
        if (now_us <= last_us_) return 0;
        phase_ += (now_us - last_us_) * bpm;
        last_us_ = now_us;
        const auto count = phase_ / kBeat;
        phase_ %= kBeat;
        return count;
    }
    std::uint64_t last_beat_us(unsigned bpm) const { return last_us_ - phase_ / bpm; }
private:
    static constexpr std::uint64_t kBeat = 60'000'000;
    std::uint64_t last_us_;
    std::uint64_t phase_ = 0;
};
}
