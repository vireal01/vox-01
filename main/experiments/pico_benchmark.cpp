#include <cstdio>

#include "audio/speech_synthesizer.hpp"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "transport/wav_serial.hpp"

namespace {

constexpr char kPhrase[] = "The moon is blue.";
std::span<std::int16_t> storage;

PcmAudio render(std::string_view selector)
{
    if (selector != "pico") {
        return {};
    }
    PcmAudio audio;
    const auto result = speech::synthesize(kPhrase, storage, audio, {100, 100, 100});
    if (result != ESP_OK) {
        std::printf("VOXPICO ERROR %s\n", esp_err_to_name(result));
        std::fflush(stdout);
    }
    return audio;
}

}  // namespace

extern "C" void app_main()
{
    auto* samples = static_cast<std::int16_t*>(heap_caps_malloc(
        speech::kMaxSamples * sizeof(std::int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ESP_ERROR_CHECK(samples ? ESP_OK : ESP_ERR_NO_MEM);
    storage = {samples, speech::kMaxSamples};
    ESP_ERROR_CHECK(wav_serial::initialize());
    std::printf("Pico benchmark at %d MHz\n", CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
    for (;;) {
        wav_serial::poll({}, render);
        if (!wav_serial::download_in_progress()) {
            vTaskDelay(1);
        }
    }
}
