#pragma once

#include <algorithm>

namespace pot {

struct Calibration {
    int min_mv;
    int max_mv;
    int low_dead_zone_mv;
    int high_dead_zone_mv;
    bool inverted = false;

    constexpr bool valid() const
    {
        return low_dead_zone_mv >= 0 && high_dead_zone_mv >= 0 &&
               min_mv + low_dead_zone_mv < max_mv - high_dead_zone_mv;
    }

    float normalize(float millivolts) const
    {
        const int low = min_mv + low_dead_zone_mv;
        const int high = max_mv - high_dead_zone_mv;
        const float fraction = std::clamp((millivolts - low) / (high - low), 0.0F, 1.0F);
        return inverted ? 1.0F - fraction : fraction;
    }
};

class Filter {
public:
    explicit Filter(Calibration calibration) : calibration_(calibration) {}

    float update(int millivolts)
    {
        if (initialized_) {
            filtered_mv_ += 0.2F * (millivolts - filtered_mv_);
        } else {
            filtered_mv_ = millivolts;
            initialized_ = true;
        }
        return calibration_.normalize(filtered_mv_);
    }

private:
    Calibration calibration_;
    float filtered_mv_ = 0;
    bool initialized_ = false;
};

inline bool moved(int current, int last)
{
    const int delta = current - last;
    return delta >= 2 || delta <= -2 || (delta != 0 && (current == 0 || current == 100));
}

}  // namespace pot
