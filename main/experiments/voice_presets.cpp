#include <array>
#include <cinttypes>
#include <cstdio>
#include <span>
#include <string_view>

#include "audio/speech_synthesizer.hpp"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "transport/wav_serial.hpp"

namespace {

constexpr char kPhrase[] = "The water remembers the cold. Where does the silence go?";
constexpr std::array<speech::SynthesisConfig, 10> kPresets{{
    {100, 100, 100},  // 01 Normal
    {60, 80, 100},    // 02 Deep
    {90, 55, 100},    // 03 Slow
    {50, 65, 100},    // 04 Giant
    {130, 150, 100},  // 05 Nervous
    {170, 120, 100},  // 06 Tiny
    {150, 100, 100},  // 07 Sharp (pitch-only control)
    {190, 75, 100},   // 08 Alien
    {100, 55, 100},   // 09 Rate-only control
    {100, 100, 50},   // 10 Gain-only control
}};
static_assert([] {
    for (auto config : kPresets) {
        if (!config.valid()) {
            return false;
        }
    }
    return true;
}());

constexpr auto kInternalHeap = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr auto kExternalHeap = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr auto kBufferBytes = speech::kMaxSamples * sizeof(std::int16_t);
std::span<std::int16_t> pcm;

PcmAudio render(std::string_view selector)
{
    if (selector.size() != 2 || selector[0] < '0' || selector[0] > '1' ||
        selector[1] < '0' || selector[1] > '9') {
        std::puts("VOXWAV ERROR INVALID_PRESET");
        std::fflush(stdout);
        return {};
    }
    const auto id = static_cast<std::size_t>(10 * (selector[0] - '0') + selector[1] - '0');
    if (id > kPresets.size()) {
        std::puts("VOXWAV ERROR INVALID_PRESET");
        std::fflush(stdout);
        return {};
    }

    PcmAudio audio;
    const auto start = esp_timer_get_time();
    const auto result = id == 0 ? speech::synthesize(kPhrase, pcm, audio)
                                : speech::synthesize(kPhrase, pcm, audio, kPresets[id - 1]);
    const auto elapsed_us = esp_timer_get_time() - start;
    if (result != ESP_OK) {
        std::printf("VOXWAV ERROR PRESET_%02zu %s\n", id, esp_err_to_name(result));
        std::fflush(stdout);
        return {};
    }

    const auto config = id == 0 ? speech::SynthesisConfig{} : kPresets[id - 1];
    std::printf("VOXPRESET %02zu %d %d %d %" PRId64 " %zu %zu %zu %zu\n",
                id, config.pitch_percent, config.rate_percent, config.gain_percent,
                elapsed_us, audio.samples.size_bytes(), kBufferBytes,
                heap_caps_get_free_size(kInternalHeap), heap_caps_get_free_size(kExternalHeap));
    return audio;
}

}  // namespace

extern "C" void app_main()
{
    ESP_ERROR_CHECK(wav_serial::initialize());
    auto* storage = static_cast<std::int16_t*>(heap_caps_malloc(kBufferBytes, kExternalHeap));
    ESP_ERROR_CHECK(storage ? ESP_OK : ESP_ERR_NO_MEM);
    pcm = {storage, speech::kMaxSamples};
    std::puts("VOX PicoTTS voice preset experiment ready");
    std::fflush(stdout);

    for (;;) {
        wav_serial::poll({}, render);
        vTaskDelay(1);
    }
}
