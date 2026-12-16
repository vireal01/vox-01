#include "phrase_bank.hpp"

#include <array>
#include <cinttypes>
#include <cstdio>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "speech_synthesizer.hpp"
#include "text/text_generator.hpp"

namespace {

constexpr char kTag[] = "phrase_bank";
constexpr std::size_t kReadyCount = 2;
constexpr std::size_t kSlotCount = kReadyCount + 1;
constexpr std::size_t kPcmBytes = kSlotCount * speech::kMaxSamples * sizeof(std::int16_t);

struct Slot {
    phrase_bank::PreparedPhrase phrase;
    std::span<std::int16_t> storage;
};

std::array<Slot, kSlotCount> slots;
QueueHandle_t ready = nullptr;
QueueHandle_t reusable = nullptr;
TaskHandle_t producer = nullptr;
Slot* current = nullptr;  // App task only. Retained for playback and WAV export.

void produce(void*)
{
    const auto samples = text_generator::sample_phrases();
    std::size_t sample_index = 0;
    std::uint32_t id = 0;
    for (;;) {
        ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
        Slot* slot = nullptr;
        xQueueReceive(reusable, &slot, portMAX_DELAY);

        const auto started = esp_timer_get_time();
        ESP_LOGI(kTag, "Preparing phrase %" PRIu32, id + 1);
        slot->phrase.text = text_generator::generate_phrase();
        if (!slot->phrase.text.front()) {
            std::snprintf(slot->phrase.text.data(), slot->phrase.text.size(), "%s", samples[sample_index]);
            sample_index = (sample_index + 1) % samples.size();
        }

        for (;;) {
            const esp_err_t err = speech::synthesize(slot->phrase.text.data(), slot->storage,
                                                      slot->phrase.audio);
            if (err == ESP_OK) {
                break;
            }
            ESP_LOGW(kTag, "Speech preparation failed: %s", esp_err_to_name(err));
            if (err == ESP_ERR_INVALID_SIZE) {
                std::snprintf(slot->phrase.text.data(), slot->phrase.text.size(), "%s", samples.front());
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
        }

        slot->phrase.id = ++id;
        ESP_LOGI(kTag, "Prepared phrase %" PRIu32 " in %" PRId64 " ms (%zu frames): %s",
                 id, (esp_timer_get_time() - started) / 1000,
                 slot->phrase.audio.samples.size(), slot->phrase.text.data());
        xQueueSend(ready, &slot, portMAX_DELAY);
    }
}

}  // namespace

esp_err_t phrase_bank::start()
{
    auto* storage = static_cast<std::int16_t*>(heap_caps_malloc(kPcmBytes, MALLOC_CAP_SPIRAM));
    if (!storage) {
        return ESP_ERR_NO_MEM;
    }
    ready = xQueueCreate(kReadyCount, sizeof(Slot*));
    reusable = xQueueCreate(kSlotCount, sizeof(Slot*));
    if (ready && reusable) {
        auto* next_storage = storage;
        for (auto& slot : slots) {
            slot.storage = {next_storage, speech::kMaxSamples};
            next_storage += speech::kMaxSamples;
            auto* entry = &slot;
            xQueueSend(reusable, &entry, 0);
        }
        const BaseType_t core = configNUMBER_OF_CORES > 1 ? 1 - xPortGetCoreID() : tskNO_AFFINITY;
        if (xTaskCreatePinnedToCore(produce, "vox_prepare", 6144, nullptr, tskIDLE_PRIORITY + 1,
                                    &producer, core) == pdPASS) {
            ESP_LOGI(kTag, "Preparing %zu phrases with %zu B of PCM storage in PSRAM",
                     kReadyCount, kPcmBytes);
            for (std::size_t i = 0; i < kReadyCount; ++i) {
                xTaskNotifyGive(producer);
            }
            return ESP_OK;
        }
    }

    if (ready) {
        vQueueDelete(ready);
        ready = nullptr;
    }
    if (reusable) {
        vQueueDelete(reusable);
        reusable = nullptr;
    }
    heap_caps_free(storage);
    return ESP_ERR_NO_MEM;
}

const phrase_bank::PreparedPhrase* phrase_bank::preview()
{
    Slot* slot = nullptr;
    return ready && xQueuePeek(ready, &slot, 0) == pdPASS ? &slot->phrase : nullptr;
}

const phrase_bank::PreparedPhrase* phrase_bank::take_next()
{
    Slot* slot = nullptr;
    if (!ready || xQueueReceive(ready, &slot, 0) != pdPASS) {
        return nullptr;
    }
    if (current) {
        xQueueSend(reusable, &current, 0);
    }
    current = slot;
    xTaskNotifyGive(producer);
    return &slot->phrase;
}
