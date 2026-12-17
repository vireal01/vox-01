#pragma once

#include <array>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

namespace pot {

using Percentages = std::array<int, 2>;  // Speed, Chaos.

// The ADC task overwrites the mailbox with the latest changed positions.
QueueHandle_t start_diagnostics();

}  // namespace pot
