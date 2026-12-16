#include <cinttypes>
#include <iterator>

#include "board.hpp"
#include "boot_button.hpp"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_check.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "speech_wav.hpp"

namespace {

constexpr char kTag[] = "vox01";
constexpr TickType_t kPollTicks = pdMS_TO_TICKS(10);
constexpr TickType_t kDebounceTicks = pdMS_TO_TICKS(30);
constexpr TickType_t kHoldTicks = pdMS_TO_TICKS(1000);
static_assert(kPollTicks > 0 && kDebounceTicks > kPollTicks && kHoldTicks > kDebounceTicks);

constexpr const char* kPhrases[] = {
    "Hardware bring-up ready. Press BOOT to change the phrase.",
    "Patch cables are the shortest path between two ideas.",
    "Every voice starts with a little bit of air.",
    "Signal check complete. The next patch is yours.",
};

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

void draw_phrase(oled::Frame& frame, std::size_t index)
{
    for (auto& page : frame) {
        page.fill(0);
    }
    oled::draw_wrapped(frame, 0, "VOX-01");
    oled::draw_wrapped(frame, 2, kPhrases[index]);
    ESP_LOGI(kTag, "Phrase %u: %s", static_cast<unsigned>(index + 1), kPhrases[index]);
}

void show_frame(Sh1106& display, const oled::Frame& frame)
{
    const esp_err_t err = display.show(frame);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "OLED update failed: %s", esp_err_to_name(err));
    }
}

esp_err_t initialize_wav_serial()
{
    uart_config_t config{};
    config.baud_rate = CONFIG_ESP_CONSOLE_UART_BAUDRATE;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_XTAL;

    ESP_RETURN_ON_ERROR(uart_param_config(UART_NUM_0, &config), kTag, "Configure WAV UART");
    ESP_RETURN_ON_ERROR(uart_set_pin(UART_NUM_0, board::kConsoleTx, board::kConsoleRx,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE),
                        kTag, "Route WAV UART");
    ESP_RETURN_ON_ERROR(uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0),
                        kTag, "Install WAV UART driver");
    uart_vfs_dev_use_driver(UART_NUM_0);
    return ESP_OK;
}

bool button_pressed()
{
    return gpio_get_level(board::kBootButton) == 0;
}

}  // namespace

extern "C" void app_main()
{
    log_boot_diagnostics();
    const esp_err_t uart_status = initialize_wav_serial();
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

    std::size_t phrase_index = 0;
    oled::Frame frame{};
    draw_phrase(frame, phrase_index);

    Sh1106 display(board::kOled);
    const esp_err_t display_status = display.initialize(frame);
    if (display_status != ESP_OK) {
        ESP_LOGW(kTag, "OLED initialization failed: %s. Phrase output is available on serial.",
                 esp_err_to_name(display_status));
    }

    BootButton boot(button_pressed(), xTaskGetTickCount(), kDebounceTicks, kHoldTicks);
    for (;;) {
        vTaskDelay(kPollTicks);
        speech::poll_serial();
        const bool pressed = button_pressed();
        switch (boot.update(pressed, xTaskGetTickCount())) {
        case BootAction::next_phrase:
            phrase_index = (phrase_index + 1) % std::size(kPhrases);
            draw_phrase(frame, phrase_index);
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
            const esp_err_t err = speech::render(kPhrases[phrase_index]);
            if (err == ESP_OK) {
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
