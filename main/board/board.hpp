#pragma once

#include "driver/gpio.h"
#include "display/sh1106.hpp"

namespace board {

inline constexpr Sh1106::Config kOled{
    .port = I2C_NUM_0,
    .sda = GPIO_NUM_8,
    .scl = GPIO_NUM_9,
    .address = 0x3c,
    .alternate_address = 0x3d,
    .clock_hz = 100'000,
    .column_offset = 2,
};

inline constexpr gpio_num_t kBootButton = GPIO_NUM_0;  // Active low, boot strap.
inline constexpr gpio_num_t kConsoleTx = GPIO_NUM_43;
inline constexpr gpio_num_t kConsoleRx = GPIO_NUM_44;

// Reserved for the future I2S DAC. Leave these pins unconfigured.
inline constexpr gpio_num_t kDacBclk = GPIO_NUM_4;
inline constexpr gpio_num_t kDacLrclk = GPIO_NUM_5;
inline constexpr gpio_num_t kDacData = GPIO_NUM_6;

}  // namespace board
