#include "speech_wav.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstring>

#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "mbedtls/base64.h"
#include "picotts.h"
#include "sdkconfig.h"

namespace {

constexpr char kTag[] = "speech";
constexpr std::size_t kMaxSamples = PICOTTS_SAMPLE_FREQ_HZ * 10;
constexpr int kMaxTextBytes = 128;
constexpr EventBits_t kCaptureDone = 1;
constexpr std::size_t kChunkBytes = 192;
static_assert(CONFIG_PICOTTS_INPUT_QUEUE_SIZE >= kMaxTextBytes);
constexpr std::uint32_t kByteRate = PICOTTS_SAMPLE_FREQ_HZ * sizeof(std::int16_t);

struct WaveHeader {
    char riff[4] = {'R', 'I', 'F', 'F'};
    std::uint32_t riff_bytes;
    char wave[4] = {'W', 'A', 'V', 'E'};
    char fmt[4] = {'f', 'm', 't', ' '};
    std::uint32_t fmt_bytes = 16;
    std::uint16_t encoding = 1;
    std::uint16_t channels = 1;
    std::uint32_t sample_rate = PICOTTS_SAMPLE_FREQ_HZ;
    std::uint32_t byte_rate = kByteRate;
    std::uint16_t frame_bytes = sizeof(std::int16_t);
    std::uint16_t sample_bits = PICOTTS_SAMPLE_BITS;
    char data[4] = {'d', 'a', 't', 'a'};
    std::uint32_t data_bytes;
};

static_assert(sizeof(WaveHeader) == 44);
static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(std::int16_t) * 8 == PICOTTS_SAMPLE_BITS);

constexpr std::size_t kBufferBytes = sizeof(WaveHeader) + kMaxSamples * sizeof(std::int16_t);

EventGroupHandle_t capture_events = nullptr;
std::atomic<bool> capturing{false};
bool engine_ready = false;
bool engine_failed = false;
std::uint8_t* scratch = nullptr;
std::uint8_t* latest = nullptr;
std::size_t latest_bytes = 0;
std::size_t export_offset = 0;
bool exporting = false;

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

    auto* out = scratch + sizeof(WaveHeader) + captured_samples * sizeof(*samples);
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

void start_export()
{
    if (exporting) {
        return;
    }
    ESP_LOGI(kTag, "WAV download requested");
    if (!latest_bytes) {
        std::puts("VOXWAV ERROR NO_RECORDING");
        std::fflush(stdout);
        return;
    }
    export_offset = 0;
    exporting = true;
    std::printf("VOXWAV BEGIN %zu\n", latest_bytes);
}

void send_next_chunk()
{
    if (!exporting) {
        return;
    }

    // One line per poll keeps the button responsive and gives the idle task
    // CPU time during a full-size transfer.
    std::array<unsigned char, 4 * (kChunkBytes / 3) + 1> encoded{};
    const std::size_t length = std::min(kChunkBytes, latest_bytes - export_offset);
    std::size_t encoded_length = 0;
    const int result = mbedtls_base64_encode(encoded.data(), encoded.size(), &encoded_length,
                                             latest + export_offset, length);
    if (result != 0) {
        std::puts("VOXWAV ERROR ENCODE");
        exporting = false;
    } else {
        std::printf("VOXWAV DATA %.*s\n", static_cast<int>(encoded_length),
                    reinterpret_cast<const char*>(encoded.data()));
        export_offset += length;
        if (export_offset == latest_bytes) {
            std::puts("VOXWAV END");
            exporting = false;
        }
    }
    std::fflush(stdout);
}

}  // namespace

esp_err_t speech::render(const char* phrase)
{
    const std::size_t text_bytes = std::strlen(phrase) + 1;
    if (text_bytes > kMaxTextBytes) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (exporting) {
        ESP_LOGI(kTag, "Finish downloading the current WAV before rendering again");
        return ESP_ERR_INVALID_STATE;
    }
    if (engine_failed) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!scratch) {
        scratch = static_cast<std::uint8_t*>(heap_caps_malloc(kBufferBytes, MALLOC_CAP_SPIRAM));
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

    const auto pcm_bytes = static_cast<std::uint32_t>(captured_samples * sizeof(std::int16_t));
    const WaveHeader header{.riff_bytes = 36 + pcm_bytes, .data_bytes = pcm_bytes};
    std::memcpy(scratch, &header, sizeof(header));
    std::swap(scratch, latest);
    latest_bytes = sizeof(header) + pcm_bytes;
    ESP_LOGI(kTag, "WAV ready: %zu bytes", latest_bytes);
    return ESP_OK;
}

void speech::poll_serial()
{
    if (!uart_is_driver_installed(UART_NUM_0)) {
        return;
    }

    constexpr char kCommand[] = "VOX_GET_WAV";
    static std::size_t used = 0;
    static bool invalid = false;
    std::array<std::uint8_t, 32> rx{};
    const int count = uart_read_bytes(UART_NUM_0, rx.data(), rx.size(), 0);
    for (int i = 0; i < count; ++i) {
        const char byte = static_cast<char>(rx[i]);
        if (byte == '\n') {
            if (!invalid && used == sizeof(kCommand) - 1) {
                start_export();
            }
            used = 0;
            invalid = false;
        } else if (byte != '\r' && !invalid) {
            if (used == sizeof(kCommand) - 1 || byte != kCommand[used]) {
                invalid = true;
            } else {
                ++used;
            }
        }
    }
    send_next_chunk();
}
