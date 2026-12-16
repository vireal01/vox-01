#include <cinttypes>
#include <iterator>

#include "board.hpp"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "vox01";
constexpr TickType_t kPollTicks = pdMS_TO_TICKS(10);
constexpr TickType_t kDebounceTicks = pdMS_TO_TICKS(30);
static_assert(kPollTicks > 0 && kDebounceTicks > kPollTicks);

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

bool button_pressed()
{
    return gpio_get_level(board::kBootButton) == 0;
}

}  // namespace

extern "C" void app_main()
{
    log_boot_diagnostics();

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

    // Seed both states from the pin so a button already held at startup is ignored.
    bool stable_pressed = button_pressed();
    bool sampled_pressed = stable_pressed;
    TickType_t changed_at = xTaskGetTickCount();
    for (;;) {
        vTaskDelay(kPollTicks);
        const bool pressed = button_pressed();
        const TickType_t now = xTaskGetTickCount();
        if (pressed != sampled_pressed) {
            sampled_pressed = pressed;
            changed_at = now;
        }
        if (sampled_pressed == stable_pressed || now - changed_at < kDebounceTicks) {
            continue;
        }
        stable_pressed = sampled_pressed;
        if (stable_pressed) {
            phrase_index = (phrase_index + 1) % std::size(kPhrases);
            draw_phrase(frame, phrase_index);
            if (display_status == ESP_OK) {
                const esp_err_t err = display.show(frame);
                if (err != ESP_OK) {
                    ESP_LOGW(kTag, "OLED update failed: %s", esp_err_to_name(err));
                }
            }
        }
    }
}
