#include "phrase_bank.hpp"

#include <algorithm>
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
#include "controls/pot_diagnostics.hpp"
#ifdef VOX_TTS_TOOLS
#include "experiment_tools.hpp"
#endif
#ifdef VOX_CMU
#include "cmu_diphone.hpp"
extern const std::uint8_t cmu_bank_start[] asm("_binary_slt_bin_start");
extern const std::uint8_t cmu_bank_end[] asm("_binary_slt_bin_end");
#endif
#include "text/text_generator.hpp"

namespace {

constexpr char kTag[] = "phrase_bank";

struct Slot {
    phrase_bank::PreparedPhrase phrase;
    std::span<std::int16_t> storage;
};

phrase_bank::PreparedFifo<Slot*> ready;
constexpr std::size_t kReadyCount = decltype(ready)::kCapacity;
constexpr std::size_t kSlotCount = kReadyCount + 1;
constexpr std::size_t kPcmBytes = kSlotCount * speech::kMaxSamples * sizeof(std::int16_t);

#ifdef VOX_TTS_TOOLS
struct ToolsRenderContext {
    voice::ToolsPreset preset;
};

voice_experiment::PhonemeParams read_phoneme_controls(void* context, std::size_t, const char*)
{
    const auto pots = pot::left_to_right(pot::percentages());
    const auto preset = static_cast<ToolsRenderContext*>(context)->preset;
    voice_experiment::PhonemeParams params;
    params.volume = preset == voice::ToolsPreset::formant ? 0.7F : 1.0F;
    if (pot::ready()) {
        params.pitch_hz = 80.0F + 1.4F * static_cast<float>(pots[0]);
        params.speed = 0.5F + 0.015F * static_cast<float>(pots[1]);
        params.voicing = static_cast<float>(pots[2]) / 100.0F;
    } else {
        params.pitch_hz = 120.0F;
        params.speed = 1.0F;
        params.voicing = 1.0F;
    }
    return params;
}

void yield_vocoder(void*)
{
    // The full-phrase vocoder emits PCM in writes as it processes phonemes.
    // Yield there so long renders continue to service the task watchdog.
    vTaskDelay(1);
}
#endif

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
    std::uint32_t topic_revision = 0;
    std::size_t sequence = 0;
    std::uint32_t id = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            Slot* slot = nullptr;
            phrase_bank::Selection selection;
            phrase_bank::PendingText pending;
            {
                const std::lock_guard lock(ready_mutex);
                if (ready.size() == kReadyCount || xQueueReceive(reusable, &slot, 0) != pdTRUE) {
                    break;
                }
                selection = ready.selection();
                pending = ready.next_text();
            }

            if (topic_revision != selection.topic_revision) {
                sequence = 0;
                topic_revision = selection.topic_revision;
            }

            const auto started = esp_timer_get_time();
            const auto topic_name = topics::name(selection.topic);
            if (!pending.text.front()) {
                ESP_LOGI(kTag, "Generating %.*s text", static_cast<int>(topic_name.size()),
                         topic_name.data());
                const auto generated = text_generator::generate_phrase(selection.topic);
                const auto fallback = text_generator::fallback_phrase(selection.topic, sequence);
                const auto& text = generated.front() ? generated : fallback;

                const std::lock_guard lock(ready_mutex);
                if (!ready.offer_text(selection, text, fallback)) {
                    recycle(slot);
                    continue;
                }
                ++sequence;
                selection = ready.selection();
                pending = ready.next_text();
            }

            const auto& preset = voice::preset(selection.preset);
            auto& phrase = slot->phrase;
            phrase.text = pending.text;
            esp_err_t err;
#if defined(VOX_CMU) || defined(VOX_TTS_TOOLS)
            if (selection.engine == voice::Engine::tinyttstools) {
#ifdef VOX_TTS_TOOLS
                ToolsRenderContext capture{selection.tools_preset};
                const auto vocoder = selection.tools_preset == voice::ToolsPreset::formant
                    ? voice_experiment::Vocoder::formant : voice_experiment::Vocoder::psola;
                const auto params = read_phoneme_controls(&capture, 0, nullptr);
                const auto result = voice_experiment::render_tools(
                    vocoder, phrase.text.data(), params, slot->storage, yield_vocoder);
                err = result.ok ? ESP_OK : ESP_FAIL;
                if (err == ESP_OK) phrase.audio = {slot->storage.first(result.samples), 16000};
#else
                err = ESP_FAIL;
#endif
            } else
#endif
#ifdef VOX_CMU
            if (selection.engine == voice::Engine::cmu) {
                const auto rendered = cmu_diphone::render(
                    {cmu_bank_start, static_cast<std::size_t>(cmu_bank_end - cmu_bank_start)},
                    phrase.text.data(), slot->storage);
                err = rendered.error == cmu_diphone::Result::Error::none ? ESP_OK : ESP_FAIL;
                if (err == ESP_OK) phrase.audio = {slot->storage.first(rendered.samples), 16000};
                else ESP_LOGW(kTag, "CMU render error %d", static_cast<int>(rendered.error));
            } else
#endif
            {
                auto synthesis = preset.synthesis;
                if (selection.engine == voice::Engine::pico && pot::ready()) {
                    const auto pots = pot::left_to_right(pot::percentages());
                    synthesis.pitch_percent = 50 + (150 * pots[0] + 50) / 100;
                    synthesis.rate_percent = 20 + (230 * pots[1] + 50) / 100;
                    // A 0–200% span keeps the full pot travel useful around 100%.
                    synthesis.gain_percent = 2 * pots[2];
                }
                err = speech::synthesize(phrase.text.data(), slot->storage, phrase.audio,
                                         synthesis);
            }
            if (selection.engine == voice::Engine::pico && err == ESP_ERR_INVALID_SIZE && pending.fallback.front() &&
                phrase.text != pending.fallback) {
                bool still_selected;
                {
                    const std::lock_guard lock(ready_mutex);
                    still_selected = selection == ready.selection();
                }
                if (still_selected) {
                    phrase.text = pending.fallback;
                    err = speech::synthesize(phrase.text.data(), slot->storage, phrase.audio,
                                             preset.synthesis);
                }
            }
            if (err != ESP_OK) {
                ESP_LOGW(kTag, "Speech preparation failed: %s", esp_err_to_name(err));
#if defined(VOX_CMU) || defined(VOX_TTS_TOOLS)
                if (selection.engine != voice::Engine::pico) {
                    const std::lock_guard lock(ready_mutex);
                    // A missing transition or oversized render must not block
                    // all later phrases. A changed selection owns its own text.
                    ready.discard_text(selection);
                }
#endif
                recycle(slot);
                // A selection change can interrupt the retry delay.
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
                continue;
            }

            phrase.id = ++id;
            phrase.selection = selection;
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
                const auto engine_name = voice::engine_name(selection.engine);
                ESP_LOGI(kTag, "Prepared %.*s phrase %" PRIu32 " [%.*s] engine=%.*s in %" PRId64 " ms (%zu frames): %s",
                         static_cast<int>(topic_name.size()), topic_name.data(), prepared.id,
                         static_cast<int>(preset.name.size()), preset.name.data(),
                         static_cast<int>(engine_name.size()), engine_name.data(),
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

bool phrase_bank::select(topics::Topic topic, voice::PresetId preset, voice::Engine engine,
                         voice::ToolsPreset tools_preset, std::uint32_t controls_revision)
{
    if (!producer) {
        return false;
    }
    {
        const std::lock_guard lock(ready_mutex);
        if (!ready.select(topic, preset, [](Slot* slot) {
                const auto text = slot->phrase.text;
                slot->phrase.audio = {};
                recycle(slot);
                return text;
            }, engine, tools_preset, controls_revision)) {
            return false;
        }
    }
    xTaskNotifyGive(producer);
    return true;
}

phrase_bank::Selection phrase_bank::selection()
{
    const std::lock_guard lock(ready_mutex);
    return ready.selection();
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
