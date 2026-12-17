#include "controls/potentiometer.hpp"

#include <cassert>
#include <cmath>

int main()
{
    constexpr pot::Calibration speed{10, 1010, 20, 20};
    constexpr pot::Calibration chaos{40, 960, 10, 30};
    static_assert(speed.valid() && chaos.valid());
    static_assert(!pot::Calibration{100, 110, 5, 5}.valid());
    static_assert(!pot::Calibration{0, 100, -1, 0}.valid());
    assert(speed.normalize(-5) == 0.0F);
    assert(speed.normalize(30) == 0.0F);
    assert(speed.normalize(510) == 0.5F);
    assert(speed.normalize(990) == 1.0F);
    assert(speed.normalize(1200) == 1.0F);
    assert(speed.normalize(500) != chaos.normalize(500));
    assert(chaos.normalize(50) == 0.0F);
    assert(chaos.normalize(930) == 1.0F);

    constexpr pot::Calibration inverted_speed{10, 1010, 20, 20, true};
    static_assert(inverted_speed.valid());
    assert(inverted_speed.normalize(-5) == 1.0F);
    assert(inverted_speed.normalize(30) == 1.0F);
    assert(inverted_speed.normalize(510) == 0.5F);
    assert(inverted_speed.normalize(990) == 0.0F);
    assert(inverted_speed.normalize(1200) == 0.0F);
    pot::Filter inverted_filter(inverted_speed);
    assert(inverted_filter.update(990) == 0.0F);
    assert(std::abs(inverted_filter.update(30) - 0.2F) < 0.0001F);

    pot::Filter speed_filter(speed);
    pot::Filter chaos_filter(chaos);
    assert(speed_filter.update(30) == 0.0F);
    assert(chaos_filter.update(490) == 0.5F);
    assert(std::abs(speed_filter.update(990) - 0.2F) < 0.0001F);
    assert(chaos_filter.update(490) == 0.5F);
    for (int i = 0; i < 50; ++i) {
        speed_filter.update(1010);
    }
    assert(speed_filter.update(1010) == 1.0F);
    assert(!pot::moved(51, 50));
    assert(pot::moved(52, 50));
    assert(pot::moved(48, 50));
    assert(pot::moved(0, 1) && pot::moved(100, 99));
    assert(!pot::moved(100, 100));
}
