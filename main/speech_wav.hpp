#pragma once

#include "esp_err.h"

namespace speech {

// Called by the application task. The engine is started on first use.
esp_err_t render(const char* phrase);

// Read an export command from UART0 without waiting for input.
void poll_serial();

}  // namespace speech
