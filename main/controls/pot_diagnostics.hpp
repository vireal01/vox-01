#pragma once

#include <array>

namespace pot {

using Percentages = std::array<int, 3>;
// ADC order is Speed/Chaos/Tone; panel order is left/center/right = Tone/Chaos/Speed.
constexpr Percentages left_to_right(Percentages adc_order)
{
    return {adc_order[2], adc_order[1], adc_order[0]};
}
void start_diagnostics();
Percentages percentages();
unsigned movement_count();
bool ready();

}  // namespace pot
