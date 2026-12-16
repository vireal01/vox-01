#include "speech_synthesizer.hpp"

#include <atomic>
#include <cstring>
#include <utility>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "picotts.h"
#include "sdkconfig.h"

namespace {

constexpr char kTag[] = "speech";
constexpr std::size_t kMaxSamples = PICOTTS_SAMPLE_FREQ_HZ * 10;
constexpr int kMaxTextBytes = 128;
constexpr EventBits_t kCaptureDone = 1;
static_assert(CONFIG_PICOTTS_INPUT_QUEUE_SIZE >= kMaxTextBytes);
static_assert(sizeof(std::int16_t) * 8 == PICOTTS_SAMPLE_BITS);

EventGroupHandle_t capture_events = nullptr;
std::atomic<bool> capturing{false};
bool engine_ready = false;
bool engine_failed = false;
std::int16_t* scratch = nullptr;
std::int16_t* latest = nullptr;

// The PicoTTS task owns these fields while capturing is set. The application
// task reads the results only after the completion event has been signaled.
std::size_t captured_samples = 0;
bool capture_overflow = false;

void collect_samples(std::int16_t* samples, unsigned count)
{
    if (!capturing.load(std::memory_order_acquire) || capture_overflow) {
        return;
    }
    if (count > kMaxSamples - captured_samples) {
        capture_overflow = true;
        return;
    }

    auto* out = scratch + captured_samples;
    std::memcpy(out, samples, count * sizeof(*samples));
    captured_samples += count;
}

void capture_idle()
{
    // PicoTTS can enter idle before receiving its first request.
    if (capturing.load(std::memory_order_acquire) && (captured_samples || capture_overflow)) {
        capturing.store(false, std::memory_order_release);
        xEventGroupSetBits(capture_events, kCaptureDone);
    }
}

}  // namespace

esp_err_t speech::synthesize(const char* phrase, PcmAudio& audio)
{
    const std::size_t text_bytes = std::strlen(phrase) + 1;
    if (text_bytes > kMaxTextBytes) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (engine_failed) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!scratch) {
        scratch = static_cast<std::int16_t*>(
            heap_caps_malloc(kMaxSamples * sizeof(*scratch), MALLOC_CAP_SPIRAM));
        if (!scratch) {
            return ESP_ERR_NO_MEM;
        }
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

    captured_samples = 0;
    capture_overflow = false;
    xEventGroupClearBits(capture_events, kCaptureDone);
    capturing.store(true, std::memory_order_release);
    picotts_add(phrase, static_cast<unsigned>(text_bytes));
    const auto flags = xEventGroupWaitBits(capture_events, kCaptureDone, pdTRUE, pdTRUE,
                                          pdMS_TO_TICKS(20'000));
    if (!(flags & kCaptureDone)) {
        capturing.store(false, std::memory_order_release);
        // Keep the scratch buffer alive in case a late engine callback is in flight.
        // Leave the previous complete recording available for download.
        engine_failed = true;
        ESP_LOGE(kTag, "TTS timed out; reset the board before retrying");
        return ESP_ERR_TIMEOUT;
    }
    if (capture_overflow) {
        return ESP_ERR_INVALID_SIZE;
    }

    std::swap(scratch, latest);
    audio = {{latest, captured_samples}, PICOTTS_SAMPLE_FREQ_HZ};
    return ESP_OK;
}
