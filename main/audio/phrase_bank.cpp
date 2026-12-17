#include "phrase_bank.hpp"

#include <array>
#include <cinttypes>
#include <mutex>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "speech_synthesizer.hpp"
#include "text/text_generator.hpp"
#include "topic_fifo.hpp"

namespace {

constexpr char kTag[] = "phrase_bank";

struct Slot {
    phrase_bank::PreparedPhrase phrase;
    std::span<std::int16_t> storage;
};

phrase_bank::TopicFifo<Slot*> ready;
constexpr std::size_t kReadyCount = decltype(ready)::kCapacity;
constexpr std::size_t kSlotCount = kReadyCount + 1;
constexpr std::size_t kPcmBytes = kSlotCount * speech::kMaxSamples * sizeof(std::int16_t);

std::mutex ready_mutex;
std::array<Slot, kSlotCount> slots;
QueueHandle_t reusable = nullptr;
TaskHandle_t producer = nullptr;
Slot* current = nullptr;  // App task only. Retained for playback, Repeat and WAV export.

void recycle(Slot* slot)
{
    xQueueSend(reusable, &slot, 0);
}

void produce(void*)
{
    phrase_bank::Selection previous{};
    std::size_t sequence = 0;
    std::uint32_t id = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            Slot* slot = nullptr;
            phrase_bank::Selection selection;
            {
                const std::lock_guard lock(ready_mutex);
                if (ready.size() == kReadyCount || xQueueReceive(reusable, &slot, 0) != pdTRUE) {
                    break;
                }
                selection = ready.selection();
            }

            if (selection != previous) {
                sequence = 0;
                previous = selection;
            }

            const auto started = esp_timer_get_time();
            const auto name = topics::name(selection.topic);
            ESP_LOGI(kTag, "Preparing %.*s phrase", static_cast<int>(name.size()), name.data());
            auto& phrase = slot->phrase;
            phrase.text = text_generator::generate_phrase(selection.topic);
            const auto fallback = text_generator::fallback_phrase(selection.topic, sequence);
            if (!phrase.text.front()) {
                phrase.text = fallback;
            }

            {
                const std::lock_guard lock(ready_mutex);
                if (selection != ready.selection()) {
                    recycle(slot);
                    continue;
                }
            }

            esp_err_t err = speech::synthesize(phrase.text.data(), slot->storage, phrase.audio);
            if (err == ESP_ERR_INVALID_SIZE && phrase.text != fallback) {
                phrase.text = fallback;
                err = speech::synthesize(phrase.text.data(), slot->storage, phrase.audio);
            }
            if (err != ESP_OK) {
                ESP_LOGW(kTag, "Speech preparation failed: %s", esp_err_to_name(err));
                recycle(slot);
                // The retry delay may be interrupted by a topic change.
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
                continue;
            }

            phrase.id = ++id;
            // Keep log data local before the app can consume and recycle the slot.
            const auto prepared = phrase;
            bool published;
            {
                const std::lock_guard lock(ready_mutex);
                published = ready.publish(selection, slot);
                if (!published) {
                    recycle(slot);
                }
            }
            if (published) {
                ++sequence;
                ESP_LOGI(kTag, "Prepared %.*s phrase %" PRIu32 " in %" PRId64 " ms (%zu frames): %s",
                         static_cast<int>(name.size()), name.data(), prepared.id,
                         (esp_timer_get_time() - started) / 1000,
                         prepared.audio.samples.size(), prepared.text.data());
            }
        }
    }
}

}  // namespace

esp_err_t phrase_bank::start()
{
    auto* storage = static_cast<std::int16_t*>(heap_caps_malloc(kPcmBytes, MALLOC_CAP_SPIRAM));
    if (!storage) {
        return ESP_ERR_NO_MEM;
    }
    reusable = xQueueCreate(kSlotCount, sizeof(Slot*));
    if (reusable) {
        auto* next_storage = storage;
        for (auto& slot : slots) {
            slot.storage = {next_storage, speech::kMaxSamples};
            next_storage += speech::kMaxSamples;
            recycle(&slot);
        }
        const BaseType_t core = configNUMBER_OF_CORES > 1 ? 1 - xPortGetCoreID() : tskNO_AFFINITY;
        if (xTaskCreatePinnedToCore(produce, "vox_prepare", 6144, nullptr, tskIDLE_PRIORITY + 1,
                                    &producer, core) == pdPASS) {
            ESP_LOGI(kTag, "Preparing %zu phrases with %zu B of PCM storage in PSRAM",
                     kReadyCount, kPcmBytes);
            xTaskNotifyGive(producer);
            return ESP_OK;
        }
        vQueueDelete(reusable);
        reusable = nullptr;
    }
    heap_caps_free(storage);
    return ESP_ERR_NO_MEM;
}

bool phrase_bank::select_topic(topics::Topic topic)
{
    if (!producer) {
        return false;
    }
    {
        const std::lock_guard lock(ready_mutex);
        if (!ready.select(topic, recycle)) {
            return false;
        }
    }
    xTaskNotifyGive(producer);
    return true;
}

std::size_t phrase_bank::ready_count()
{
    const std::lock_guard lock(ready_mutex);
    return ready.size();
}

const phrase_bank::PreparedPhrase* phrase_bank::take_next()
{
    Slot* slot = nullptr;
    {
        const std::lock_guard lock(ready_mutex);
        slot = ready.take();
    }
    if (!slot) {
        return nullptr;
    }
    release_current();
    current = slot;
    xTaskNotifyGive(producer);
    return &slot->phrase;
}

void phrase_bank::release_current()
{
    if (current) {
        recycle(current);
        current = nullptr;
        xTaskNotifyGive(producer);
    }
}
