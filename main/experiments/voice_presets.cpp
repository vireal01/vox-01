#include <array>
#include <cinttypes>
#include <cstdio>
#include <span>
#include <string_view>

#include "audio/speech_synthesizer.hpp"
#include "audio/voice_presets.hpp"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "transport/wav_serial.hpp"

namespace {

constexpr char kPhrase[] = "The water remembers the cold. Where does the silence go?";
constexpr std::array<speech::SynthesisConfig, 2> kControls{{
    {100, 55, 100},  // 09 Rate-only control
    {100, 100, 50},  // 10 Gain-only control
}};
static_assert(kControls[0].valid() && kControls[1].valid());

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
    if (id > voice::kPresets.size() + kControls.size()) {
        std::puts("VOXWAV ERROR INVALID_PRESET");
        std::fflush(stdout);
        return {};
    }

    const auto config = id == 0 ? speech::SynthesisConfig{}
                      : id <= voice::kPresets.size() ? voice::kPresets[id - 1].synthesis
                      : kControls[id - voice::kPresets.size() - 1];
    PcmAudio audio;
    const auto start = esp_timer_get_time();
    const auto result = speech::synthesize(kPhrase, pcm, audio, config);
    const auto elapsed_us = esp_timer_get_time() - start;
    if (result != ESP_OK) {
        std::printf("VOXWAV ERROR PRESET_%02zu %s\n", id, esp_err_to_name(result));
        std::fflush(stdout);
        return {};
    }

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
