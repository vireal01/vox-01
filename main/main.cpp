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
#include "audio/phrase_bank.hpp"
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

void draw_preview(oled::Frame& frame, const phrase_bank::PreparedPhrase* phrase)
{
    frame = {};
    oled::draw_wrapped(frame, 0, "VOX-01");
    if (phrase) {
        oled::draw_wrapped(frame, 2, phrase->text.data());
        ESP_LOGI(kTag, "Preview %" PRIu32 ": %s", phrase->id, phrase->text.data());
    } else {
        oled::draw_wrapped(frame, 2, "Preparing speech");
    }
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

    const esp_err_t dac_status = dac_playback::initialize();
    if (dac_status != ESP_OK) {
        ESP_LOGW(kTag, "I2S initialization failed: %s", esp_err_to_name(dac_status));
    }
    const esp_err_t bank_status = phrase_bank::start();
    if (bank_status != ESP_OK) {
        ESP_LOGE(kTag, "Phrase bank unavailable: %s", esp_err_to_name(bank_status));
    }

    const phrase_bank::PreparedPhrase* latest = nullptr;
    const phrase_bank::PreparedPhrase* shown = nullptr;
    oled::Frame frame{};
    draw_preview(frame, nullptr);
    if (bank_status != ESP_OK) {
        frame = {};
        oled::draw_wrapped(frame, 0, "VOX-01 Bank Error");
    }

    Sh1106 display(board::kOled);
    const esp_err_t display_status = display.initialize(frame);
    if (display_status != ESP_OK) {
        ESP_LOGW(kTag, "OLED initialization failed: %s. Phrase output is available on serial.",
                 esp_err_to_name(display_status));
    }

    BootButton boot(button_pressed(), xTaskGetTickCount(), kDebounceTicks, kHoldTicks);
    for (;;) {
        vTaskDelay(kPollTicks);
        wav_serial::poll(latest ? latest->audio : PcmAudio{});

        const auto* preview = phrase_bank::preview();
        if (preview != shown) {
            shown = preview;
            draw_preview(frame, shown);
            if (display_status == ESP_OK) {
                show_frame(display, frame);
            }
        }

        if (boot.update(button_pressed(), xTaskGetTickCount()) == BootAction::none) {
            continue;
        }
        if (wav_serial::download_in_progress()) {
            ESP_LOGI(kTag, "Finish downloading the current WAV before playing again");
            continue;
        }

        const auto* next = phrase_bank::take_next();
        if (!next) {
            ESP_LOGI(kTag, "No prepared phrase yet");
            continue;
        }

        latest = next;
        const auto started = esp_timer_get_time();
        ESP_LOGI(kTag, "Playing phrase %" PRIu32 " (%zu frames): %s",
                 latest->id, latest->audio.samples.size(), latest->text.data());
        const esp_err_t playback_status = dac_playback::play(latest->audio);
        if (playback_status == ESP_OK) {
            ESP_LOGI(kTag, "I2S playback complete in %" PRId64 " ms",
                     (esp_timer_get_time() - started) / 1000);
        } else {
            ESP_LOGW(kTag, "I2S playback failed: %s", esp_err_to_name(playback_status));
        }
    }
}
