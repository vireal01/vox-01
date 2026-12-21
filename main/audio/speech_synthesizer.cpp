#include "speech_synthesizer.hpp"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "picotts.h"
#include "sdkconfig.h"
#ifdef VOX_PICO_BENCHMARK
#include "esp_timer.h"
#include <cinttypes>
#include "picoapi.h"
#endif

namespace {

constexpr char kTag[] = "speech";
static_assert(speech::kMaxSamples == PICOTTS_SAMPLE_FREQ_HZ * 10);
constexpr int kMaxTextBytes = 128;
constexpr char kProsodyFormat[] =
    "<pitch level=\"%d\"><speed level=\"%d\"><volume level=\"%d\">"
    "%s</volume></speed></pitch><volume level=\"50\">";
constexpr auto kMaxRequestBytes = kMaxTextBytes + sizeof(kProsodyFormat);
constexpr EventBits_t kCaptureDone = 1;
constexpr std::size_t kSamplesBetweenYields = 2048;
static_assert(CONFIG_PICOTTS_INPUT_QUEUE_SIZE >= kMaxTextBytes);
static_assert(sizeof(std::int16_t) * 8 == PICOTTS_SAMPLE_BITS);

EventGroupHandle_t capture_events = nullptr;
std::atomic<bool> capturing{false};
bool engine_ready = false;
bool engine_failed = false;
std::span<std::int16_t> target;

// The PicoTTS task owns these fields while capturing is set. The producer
// task reads the results only after the completion event has been signaled.
std::size_t captured_samples = 0;
std::size_t samples_since_yield = 0;
bool capture_overflow = false;

#ifdef VOX_PICO_BENCHMARK
std::int64_t start_us = 0;
std::int64_t first_pcm_us = 0;
std::int64_t last_pcm_us = 0;
std::int64_t idle_us = 0;
#endif

void collect_samples(std::int16_t* samples, unsigned count)
{
    if (!capturing.load(std::memory_order_acquire)) {
        return;
    }
#ifdef VOX_PICO_BENCHMARK
    last_pcm_us = esp_timer_get_time();
    if (first_pcm_us == 0) first_pcm_us = last_pcm_us;
#endif
    if (!capture_overflow) {
        if (count > target.size() - captured_samples) {
            capture_overflow = true;
        } else {
            auto* out = target.data() + captured_samples;
            std::memcpy(out, samples, count * sizeof(*samples));
            captured_samples += count;
        }
    }

    // Pico can run for seconds without blocking while it produces PCM.
    // Let the idle task run, including while Pico drains an oversized result.
    samples_since_yield += count;
    if (samples_since_yield >= kSamplesBetweenYields) {
        samples_since_yield = 0;
        vTaskDelay(1);
    }
}

void capture_idle()
{
    // PicoTTS can enter idle before receiving its first request.
    if (capturing.load(std::memory_order_acquire) && (captured_samples || capture_overflow)) {
#ifdef VOX_PICO_BENCHMARK
        idle_us = esp_timer_get_time();
#endif
        capturing.store(false, std::memory_order_release);
        xEventGroupSetBits(capture_events, kCaptureDone);
    }
}

esp_err_t capture(const char* request, std::size_t text_bytes,
                  std::span<std::int16_t> storage, PcmAudio& audio)
{
    if (storage.empty()) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (engine_failed) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!engine_ready) {
        capture_events = xEventGroupCreate();
        if (!capture_events) {
            return ESP_ERR_NO_MEM;
        }
        picotts_set_idle_notify(capture_idle);
        if (!picotts_init(tskIDLE_PRIORITY + 1, collect_samples, -1)) {
            engine_failed = true;
            return ESP_FAIL;
        }
        engine_ready = true;
    }

    target = storage;
    captured_samples = 0;
    samples_since_yield = 0;
    capture_overflow = false;
    xEventGroupClearBits(capture_events, kCaptureDone);
#ifdef VOX_PICO_BENCHMARK
    start_us = 0;
    first_pcm_us = 0;
    const auto submit_us = esp_timer_get_time();
#endif
    capturing.store(true, std::memory_order_release);
    picotts_add(request, static_cast<unsigned>(text_bytes));
    const auto flags = xEventGroupWaitBits(capture_events, kCaptureDone, pdTRUE, pdTRUE,
                                          pdMS_TO_TICKS(20'000));
    if (!(flags & kCaptureDone)) {
        capturing.store(false, std::memory_order_release);
        // Keep the failed render out of circulation and require a reset.
        engine_failed = true;
        ESP_LOGE(kTag, "TTS timed out; reset the board before retrying");
        return ESP_ERR_TIMEOUT;
    }
    if (capture_overflow) {
        return ESP_ERR_INVALID_SIZE;
    }

#ifdef VOX_PICO_BENCHMARK
    const auto ready_us = esp_timer_get_time();
    std::printf("VOXPICO %" PRId64 " %" PRId64 " %" PRId64 " %" PRId64
                " %" PRId64 " %" PRId64 "\n",
                start_us - submit_us, first_pcm_us - start_us,
                last_pcm_us - first_pcm_us, idle_us - last_pcm_us,
                ready_us - submit_us, ready_us - idle_us);
#endif
    audio = {storage.first(captured_samples), PICOTTS_SAMPLE_FREQ_HZ};
    return ESP_OK;
}

}  // namespace

#ifdef VOX_PICO_BENCHMARK
extern "C" pico_Status __real_pico_putTextUtf8(pico_Engine, const pico_Char*, pico_Int16,
                                              pico_Int16*);

extern "C" pico_Status __wrap_pico_putTextUtf8(pico_Engine engine, const pico_Char* text,
                                              pico_Int16 size, pico_Int16* processed)
{
    if (capturing.load(std::memory_order_acquire) && start_us == 0) {
        start_us = esp_timer_get_time();
    }
    return __real_pico_putTextUtf8(engine, text, size, processed);
}
#endif

esp_err_t speech::synthesize(const char* phrase, std::span<std::int16_t> storage, PcmAudio& audio)
{
    if (!phrase) {
        return ESP_ERR_INVALID_ARG;
    }
    const auto text_bytes = std::strlen(phrase) + 1;
    if (text_bytes > kMaxTextBytes) {
        return ESP_ERR_INVALID_SIZE;
    }
    return capture(phrase, text_bytes, storage, audio);
}

esp_err_t speech::synthesize(const char* phrase, std::span<std::int16_t> storage,
                             PcmAudio& audio, SynthesisConfig config)
{
    if (!phrase || !config.valid() || std::strchr(phrase, '<')) {
        return ESP_ERR_INVALID_ARG;
    }
    if (config.pitch_percent == 100 && config.rate_percent == 100 && config.gain_percent == 100) {
        return synthesize(phrase, storage, audio);
    }
    if (std::strlen(phrase) >= kMaxTextBytes) {
        return ESP_ERR_INVALID_SIZE;
    }

    // Pico starts at volume level 50, while </volume> restores level 100.
    // Send an explicit level-50 command at the end for subsequent plain text.
    std::array<char, kMaxRequestBytes> request{};
    const int count = std::snprintf(request.data(), request.size(), kProsodyFormat,
                                    config.pitch_percent, config.rate_percent,
                                    config.gain_percent / 2, phrase);
    if (count < 0 || static_cast<std::size_t>(count) >= request.size()) {
        return ESP_ERR_INVALID_SIZE;
    }
    return capture(request.data(), static_cast<std::size_t>(count) + 1, storage, audio);
}
