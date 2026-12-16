#include <cinttypes>

#include "board/board.hpp"
#include "controls/boot_button.hpp"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "audio/dac_playback.hpp"
#include "audio/speech_synthesizer.hpp"
#include "text/text_generator.hpp"
#include "transport/wav_serial.hpp"

namespace {

constexpr char kTag[] = "vox01";
constexpr TickType_t kPollTicks = pdMS_TO_TICKS(10);
constexpr TickType_t kDebounceTicks = pdMS_TO_TICKS(30);
constexpr TickType_t kHoldTicks = pdMS_TO_TICKS(1000);
static_assert(kPollTicks > 0 && kDebounceTicks > kPollTicks && kHoldTicks > kDebounceTicks);

void log_boot_diagnostics()
{
    esp_chip_info_t chip{};
    esp_chip_info(&chip);
    ESP_LOGI(kTag, "VOX-01 | ESP32-S3 (model %d), %u cores, revision %u.%u, IDF %s",
             static_cast<int>(chip.model), static_cast<unsigned>(chip.cores),
             static_cast<unsigned>(chip.revision / 100),
             static_cast<unsigned>(chip.revision % 100), esp_get_idf_version());

    std::uint32_t flash_size = 0;
    const esp_err_t flash_status = esp_flash_get_physical_size(nullptr, &flash_size);
    if (flash_status == ESP_OK) {
        ESP_LOGI(kTag, "Detected flash: %" PRIu32 " bytes", flash_size);
    } else {
        ESP_LOGW(kTag, "Could not read flash size: %s", esp_err_to_name(flash_status));
    }

    const std::size_t psram_size = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
    ESP_LOGI(kTag, "Free 8-bit heap: %zu bytes internal, %zu bytes PSRAM",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ESP_LOGI(kTag, "Detected PSRAM: %zu bytes", psram_size);
}

void draw_phrase(oled::Frame& frame, std::size_t index, const char* phrase)
{
    for (auto& page : frame) {
        page.fill(0);
    }
    oled::draw_wrapped(frame, 0, "VOX-01");
    oled::draw_wrapped(frame, 2, phrase);
    ESP_LOGI(kTag, "Phrase %u: %s", static_cast<unsigned>(index + 1), phrase);
}

void show_frame(Sh1106& display, const oled::Frame& frame)
{
    const esp_err_t err = display.show(frame);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "OLED update failed: %s", esp_err_to_name(err));
    }
}

bool button_pressed()
{
    return gpio_get_level(board::kBootButton) == 0;
}

}  // namespace

extern "C" void app_main()
{
    log_boot_diagnostics();
    const esp_err_t uart_status = wav_serial::initialize();
    if (uart_status != ESP_OK) {
        ESP_LOGW(kTag, "WAV download disabled: %s", esp_err_to_name(uart_status));
    } else {
        ESP_LOGI(kTag, "WAV UART ready (TX GPIO %d, RX GPIO %d)",
                 static_cast<int>(board::kConsoleTx), static_cast<int>(board::kConsoleRx));
    }

    gpio_config_t button_config{};
    button_config.pin_bit_mask = 1ULL << board::kBootButton;
    button_config.mode = GPIO_MODE_INPUT;
    button_config.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&button_config));

    const auto phrases = text_generator::sample_phrases();
    std::size_t phrase_index = 0;
    auto generated = text_generator::generate_phrase();
    const char* selected = generated.front() ? generated.data() : phrases[phrase_index];
    PcmAudio latest_audio;
    oled::Frame frame{};
    draw_phrase(frame, phrase_index, selected);

    Sh1106 display(board::kOled);
    const esp_err_t display_status = display.initialize(frame);
    if (display_status != ESP_OK) {
        ESP_LOGW(kTag, "OLED initialization failed: %s. Phrase output is available on serial.",
                 esp_err_to_name(display_status));
    }

    BootButton boot(button_pressed(), xTaskGetTickCount(), kDebounceTicks, kHoldTicks);
    for (;;) {
        vTaskDelay(kPollTicks);
        wav_serial::poll(latest_audio);
        const bool pressed = button_pressed();
        switch (boot.update(pressed, xTaskGetTickCount())) {
        case BootAction::next_phrase:
            if (text_generator::llm_enabled() && wav_serial::download_in_progress()) {
                break;
            }
            generated = text_generator::generate_phrase();
            if (!generated.front()) {
                phrase_index = (phrase_index + 1) % phrases.size();
            }
            selected = generated.front() ? generated.data() : phrases[phrase_index];
            draw_phrase(frame, phrase_index, selected);
            if (display_status == ESP_OK) {
                show_frame(display, frame);
            }
            break;
        case BootAction::render: {
            ESP_LOGI(kTag, "Rendering phrase %u", static_cast<unsigned>(phrase_index + 1));
            if (display_status == ESP_OK) {
                frame[0].fill(0);
                oled::draw_wrapped(frame, 0, "VOX-01 Rendering");
                show_frame(display, frame);
            }
            esp_err_t err = ESP_ERR_INVALID_STATE;
            if (wav_serial::download_in_progress()) {
                ESP_LOGI(kTag, "Finish downloading the current WAV before rendering again");
            } else {
                text_generator::prefetch_phrase();
                const auto started = esp_timer_get_time();
                err = speech::synthesize(selected, latest_audio);
                ESP_LOGI(kTag, "TTS: %" PRId64 " ms, PSRAM free %zu B",
                         (esp_timer_get_time() - started) / 1000,
                         heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            }
            if (err == ESP_OK) {
                if (display_status == ESP_OK) {
                    frame[0].fill(0);
                    oled::draw_wrapped(frame, 0, "VOX-01 Playing");
                    show_frame(display, frame);
                }
                const auto playback_started = esp_timer_get_time();
                ESP_LOGI(kTag, "Playing %zu PCM frames at %" PRIu32 " Hz over I2S",
                         latest_audio.samples.size(), latest_audio.sample_rate_hz);
                const esp_err_t playback_status = dac_playback::play(latest_audio);
                if (playback_status == ESP_OK) {
                    ESP_LOGI(kTag, "I2S playback complete in %" PRId64 " ms",
                             (esp_timer_get_time() - playback_started) / 1000);
                } else {
                    ESP_LOGW(kTag, "I2S playback failed: %s", esp_err_to_name(playback_status));
                }
                ESP_LOGI(kTag, "Phrase %u ready to download", static_cast<unsigned>(phrase_index + 1));
            } else {
                ESP_LOGW(kTag, "Speech render failed: %s", esp_err_to_name(err));
            }
            if (display_status == ESP_OK) {
                frame[0].fill(0);
                oled::draw_wrapped(frame, 0, err == ESP_OK ? "VOX-01 WAV Ready" : "VOX-01 TTS Error");
                show_frame(display, frame);
            }
            break;
        }
        case BootAction::none:
            break;
        }
    }
}
