#pragma once

#include <array>
#include <cstdint>

#include "controls/potentiometer.hpp"
#include "driver/gpio.h"
#include "hal/adc_types.h"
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
    .rotate_180 = true,
};

inline constexpr gpio_num_t kBootButton = GPIO_NUM_0;  // Active low, boot strap.
inline constexpr gpio_num_t kEncoderA = GPIO_NUM_18;
inline constexpr gpio_num_t kEncoderB = GPIO_NUM_21;
inline constexpr gpio_num_t kEncoderSwitch = GPIO_NUM_47;
inline constexpr gpio_num_t kTriggerButton = GPIO_NUM_11;
inline constexpr gpio_num_t kRepeatButton = GPIO_NUM_12;
inline constexpr gpio_num_t kVoiceButton = GPIO_NUM_13;
// Driven by the prototype's 3.3 V SN74HC14N outputs.
inline constexpr gpio_num_t kExternalClock = GPIO_NUM_17;
inline constexpr gpio_num_t kExternalTrigger = GPIO_NUM_16;
// OP-XY SYNC8 emits eighth-note pulses.
inline constexpr unsigned kExternalClockPpqn = 2;
inline constexpr std::uint64_t kExternalClockInactivityUs = 2'000'000;
static_assert(kExternalClockPpqn > 0 && kExternalClockInactivityUs > 0);
inline constexpr std::array kPanelButtons{
    kEncoderSwitch, kTriggerButton, kRepeatButton, kVoiceButton,
};

struct PotInput {
    const char* name;
    gpio_num_t gpio;
    adc_channel_t channel;
    adc_atten_t attenuation;
    pot::Calibration travel;
};

inline constexpr auto kPotAdcUnit = ADC_UNIT_1;
inline constexpr std::array kPots{
    PotInput{"Speed", GPIO_NUM_1, ADC_CHANNEL_0, ADC_ATTEN_DB_6, {0, 990, 25, 25, true}},
    PotInput{"Chaos", GPIO_NUM_2, ADC_CHANNEL_1, ADC_ATTEN_DB_2_5, {0, 1045, 25, 25, true}},
    PotInput{"Tone", GPIO_NUM_3, ADC_CHANNEL_2, ADC_ATTEN_DB_2_5, {0, 1005, 25, 25, true}},
};
static_assert([] {
    for (const auto& input : kPots) {
        if (!input.travel.valid()) return false;
    }
    return true;
}());

inline constexpr gpio_num_t kConsoleTx = GPIO_NUM_43;
inline constexpr gpio_num_t kConsoleRx = GPIO_NUM_44;

// PCM5102A in three-wire I2S mode.
inline constexpr gpio_num_t kDacBclk = GPIO_NUM_4;
inline constexpr gpio_num_t kDacLrclk = GPIO_NUM_5;
inline constexpr gpio_num_t kDacData = GPIO_NUM_6;

}  // namespace board
