#pragma once

#include <array>
#include <cstdint>

namespace oled {

enum class Gaze : std::uint8_t { left, center, right };

class GazeClock {
public:
    Gaze update(unsigned beat)
    {
        const auto elapsed = beat - last_beat_;
        last_beat_ = beat;
        if (elapsed != 0) {
            const auto previous = phase_ == kBeforeFirstBeat ? kCycleSize - 1 : phase_;
            phase_ = (previous + elapsed % kCycleSize) % kCycleSize;
        }
        return phase_ == kBeforeFirstBeat ? Gaze::center : kCycle[phase_];
    }

private:
    static constexpr std::array kCycle{Gaze::left, Gaze::center, Gaze::right,
                                       Gaze::center};
    static constexpr unsigned kCycleSize = kCycle.size();
    static constexpr unsigned kBeforeFirstBeat = kCycleSize;
    unsigned last_beat_ = 0;
    unsigned phase_ = kBeforeFirstBeat;
};

}  // namespace oled
