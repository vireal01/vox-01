#pragma once

#include <array>

namespace pot {

using Percentages = std::array<int, 3>;
void start_diagnostics();
Percentages percentages();
unsigned movement_count();

}  // namespace pot
