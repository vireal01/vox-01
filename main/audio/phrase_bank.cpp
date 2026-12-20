#include "phrase_bank.hpp"

#include <algorithm>
#include <atomic>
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
#include "panel_fx.hpp"
#include "controls/pot_diagnostics.hpp"
#ifdef VOX_TTS_TOOLS
#include "experiment_tools.hpp"
#include "TinyTTSTools/Vocoder/FormantVoiceConfig.h"
#include "duration_profile.hpp"
#include "phoneme_sequence.hpp"
#endif
#ifdef VOX_DIPHONE
#include "experiment_diphone.hpp"
#endif
#ifdef VOX_CMU
#include "cmu_diphone.hpp"
extern const std::uint8_t cmu_bank_start[] asm("_binary_slt_bin_start");
extern const std::uint8_t cmu_bank_end[] asm("_binary_slt_bin_end");
#endif
#include "text/text_generator.hpp"
#include "viseme.hpp"

namespace {

constexpr char kTag[] = "phrase_bank";

struct Slot {
    phrase_bank::PreparedPhrase phrase;
    std::span<std::int16_t> storage;
};

phrase_bank::PreparedFifo<Slot*> ready;
constexpr std::size_t kReadyCount = decltype(ready)::kCapacity;
constexpr std::size_t kSlotCount = kReadyCount + 1;
#ifdef VOX_TTS_TOOLS
// The vocoders and their per-phoneme DSP run on the producer's stack.
constexpr std::uint32_t kProducerStackBytes = 12 * 1024;
#else
constexpr std::uint32_t kProducerStackBytes = 6 * 1024;
#endif
constexpr std::uint32_t kRhythmSampleRate = 16'000;
constexpr std::size_t kPcmBytes = kSlotCount * speech::kMaxSamples * sizeof(std::int16_t);

#ifdef VOX_TTS_TOOLS
voice_experiment::PhonemeParams read_phoneme_controls(voice::ToolsPreset preset)
{
    const auto pots = pot::left_to_right(pot::percentages());
    const bool formant = preset == voice::ToolsPreset::formant;
    voice_experiment::PhonemeParams params{.pitch_hz = 120.0F, .volume = formant ? 0.7F : 1.0F};
    if (pot::ready()) {
        params.pitch_hz = voice::tools_pitch_hz(pots[0]);
        if (!formant) params.speed = 0.5F + 0.015F * static_cast<float>(pots[1]);
        if (formant) params.voicing = pots[1] / 100.0F;
    }
    return params;
}

FormantVoiceConfig formant_config(std::size_t index)
{
    const auto& preset = voice::kFormantPresets[index];
    FormantVoiceConfig config;
    config.mouthScale = preset.mouth_scale;
    config.throatScale = preset.throat_scale;
    config.spectralTilt = preset.spectral_tilt;
    config.enableF4 = true;
    config.overlapMs = 0;
    config.jitterPct = 0;
    config.shimmerPct = 0;
    config.breathiness = 0.047F;
    return config;
}

void yield_vocoder(void*)
{
    // The full-phrase vocoder emits PCM in writes as it processes phonemes.
    // Yield there so long renders continue to service the task watchdog.
    vTaskDelay(1);
}

#endif

void build_pico_mouth_timeline(phrase_bank::PreparedPhrase& phrase)
{
    phrase.visemes.clear();
    constexpr std::size_t kWindow = 800;
    const auto pcm = phrase.audio.samples;
    auto active_pose = voice_experiment::Viseme::closed;
    for (std::size_t start = 0; start < pcm.size(); start += kWindow) {
        const auto count = std::min(kWindow, pcm.size() - start);
        std::uint32_t sum = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto sample = static_cast<std::int32_t>(pcm[start + i]);
            sum += static_cast<std::uint32_t>(sample < 0 ? -sample : sample);
        }
        const auto mean = sum / count;
        if (active_pose == voice_experiment::Viseme::closed) {
            if (mean >= 450) active_pose = mean >= 4000 ? voice_experiment::Viseme::wide_open : voice_experiment::Viseme::spread;
        } else if (active_pose == voice_experiment::Viseme::spread) {
            if (mean < 300) active_pose = voice_experiment::Viseme::closed;
            else if (mean >= 4000) active_pose = voice_experiment::Viseme::wide_open;
        } else {
            if (mean < 300) active_pose = voice_experiment::Viseme::closed;
            else if (mean < 3000) active_pose = voice_experiment::Viseme::spread;
        }
        if (!phrase.visemes.append(static_cast<std::uint32_t>(start), active_pose)) break;
    }
    phrase.visemes.append(static_cast<std::uint32_t>(pcm.size()), voice_experiment::Viseme::closed);
}

std::mutex ready_mutex;
voice_experiment::PlanStatus rhythm_preparation = voice_experiment::PlanStatus::ok;

bool rhythm_supported(const phrase_bank::Selection& selection)
{
#ifdef VOX_TTS_TOOLS
    return selection.engine == voice::Engine::tinyttstools &&
           selection.tools_preset != voice::ToolsPreset::diphone;
#else
    (void)selection;
    return false;
#endif
}

#ifdef VOX_TTS_TOOLS
esp_err_t render_rhythm(Slot& slot, const phrase_bank::Selection& selection,
                        voice_experiment::Vocoder vocoder, voice_experiment::PhonemeParams params,
                        const phrase_bank::PendingText& pending, std::size_t sequence,
                        const FormantVoiceConfig* config_voice)
{
    using namespace voice_experiment;
    // The producer is the only caller. Keep the bounded plan off its DSP stack.
    static AnalyzedPhrase analyzed;
    static SpeechPlan plan;
    auto config = *selection.rhythm;
    config.revision = selection.revision;
    const auto profile = duration_profile(vocoder == Vocoder::formant
        ? DurationEngine::formant : DurationEngine::psola);
    auto status = PlanStatus::no_fit;
    constexpr int kAttempts = 4;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        if (attempt == 0) slot.phrase.text = pending.text;
        else if (attempt == kAttempts - 1) {
            slot.phrase.text = pending.fallback.front() ? pending.fallback
                : text_generator::fallback_phrase(selection.topic, sequence);
        } else {
            slot.phrase.text = text_generator::generate_phrase(
                selection.topic, static_cast<std::uint8_t>(4 - attempt));
            if (!slot.phrase.text.front()) continue;
        }
        status = analyze_phrase(slot.phrase.text.data(), analyzed);
        if (status == PlanStatus::ok) {
            status = schedule(analyzed, config, profile, kRhythmSampleRate,
                              static_cast<std::uint32_t>(slot.storage.size()), plan);
        }
        if (status == PlanStatus::ok || status == PlanStatus::capacity_exceeded ||
            status == PlanStatus::invalid_config) break;
    }
    {
        const std::lock_guard lock(ready_mutex);
        if (selection != ready.selection()) return ESP_ERR_INVALID_STATE;
        rhythm_preparation = status;
    }
    if (status != PlanStatus::ok) return ESP_ERR_INVALID_SIZE;
    const auto result = render_tools(vocoder, analyzed, plan, params, slot.storage,
                                     yield_vocoder, nullptr, &slot.phrase.visemes, config_voice);
    if (!result.ok || result.samples != plan.total_samples) return ESP_FAIL;
    slot.phrase.audio = {slot.storage.first(result.samples), kRhythmSampleRate};
    return ESP_OK;
}
#endif

std::array<Slot, kSlotCount> slots;
QueueHandle_t reusable = nullptr;
TaskHandle_t producer = nullptr;
Slot* current = nullptr;  // App task only. Retained for playback, Repeat and WAV export.
std::atomic<bool> rendering{false};
std::atomic<int> rendering_engine{static_cast<int>(voice::Engine::pico)};
std::atomic<int> rendering_tools_preset{static_cast<int>(voice::ToolsPreset::psola)};

void set_render_state(bool active, const phrase_bank::Selection& selection)
{
    if (active) {
        rendering_engine.store(static_cast<int>(selection.engine), std::memory_order_relaxed);
        rendering_tools_preset.store(static_cast<int>(selection.tools_preset), std::memory_order_relaxed);
    }
    rendering.store(active, std::memory_order_release);
}

void recycle(Slot* slot)
{
    xQueueSend(reusable, &slot, 0);
}

#ifdef VOX_DIPHONE_BENCHMARK
void benchmark_diphone()
{
    constexpr auto phrase = "The water remembers everything.";
    // The producer owns all slots until it starts publishing them below.
    for (unsigned attempt = 0; attempt < 6; ++attempt) {
        const auto yield = attempt == 5 ? yield_vocoder : nullptr;
        const auto start = esp_timer_get_time();
        const auto result = voice_experiment::render_diphone(phrase, {}, slots.front().storage, yield);
        const auto elapsed = esp_timer_get_time() - start;
        ESP_LOGI(kTag, "DIPHONE bench run=%u yield=%d ok=%d render_us=%" PRId64 " frames=%zu",
                 attempt + 1, yield != nullptr, result.ok, elapsed, result.samples);
        vTaskDelay(1);
    }
}
#endif

void produce(void*)
{
    std::uint32_t topic_revision = 0;
    std::size_t sequence = 0;
    std::uint32_t id = 0;
#ifdef VOX_DIPHONE_BENCHMARK
    benchmark_diphone();
#endif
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
                if (selection.rhythm && !rhythm_supported(selection)) {
                    rhythm_preparation = voice_experiment::PlanStatus::unsupported_engine;
                    recycle(slot);
                    break;
                }
                pending = ready.next_text();
            }

            if (topic_revision != selection.topic_revision) {
                sequence = 0;
                topic_revision = selection.topic_revision;
            }

            const auto started = esp_timer_get_time();
            const auto topic_name = topics::name(selection.topic);
            set_render_state(true, selection);
            if (!pending.text.front()) {
                ESP_LOGI(kTag, "Generating %.*s text", static_cast<int>(topic_name.size()),
                         topic_name.data());
                const auto generated = text_generator::generate_phrase(selection.topic);
                const auto fallback = text_generator::fallback_phrase(selection.topic, sequence);
                const auto& text = generated.front() ? generated : fallback;

                const std::lock_guard lock(ready_mutex);
                if (!ready.offer_text(selection, text, fallback)) {
                    set_render_state(false, selection);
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
            if (selection.rhythm && !rhythm_supported(selection)) {
                {
                    const std::lock_guard lock(ready_mutex);
                    if (selection == ready.selection())
                        rhythm_preparation = voice_experiment::PlanStatus::unsupported_engine;
                }
                set_render_state(false, selection);
                recycle(slot);
                continue;
            }
#if defined(VOX_CMU) || defined(VOX_TTS_TOOLS)
#ifdef VOX_DIPHONE
            if (selection.engine == voice::Engine::tinyttstools &&
                selection.tools_preset == voice::ToolsPreset::diphone) {
                const auto pots = pot::left_to_right(pot::percentages());
                const auto params = pot::ready()
                    ? voice_experiment::diphone_panel_controls(pots[0], pots[1], 100)
                    : voice_experiment::DiphoneControls{};
                const auto start = esp_timer_get_time();
                const auto result = voice_experiment::render_diphone(
                    phrase.text.data(), params, slot->storage, yield_vocoder);
                err = result.ok ? ESP_OK : ESP_FAIL;
                if (err == ESP_OK) {
                    phrase.audio = {slot->storage.first(result.samples), 16000};
                    phrase.visemes.clear();
                    ESP_LOGI(kTag, "DIPHONE render_us=%" PRId64 " frames=%zu: %s",
                             esp_timer_get_time() - start, result.samples, phrase.text.data());
                }
            } else
#endif
            if (selection.engine == voice::Engine::tinyttstools) {
#ifdef VOX_TTS_TOOLS
                const auto vocoder = selection.tools_preset == voice::ToolsPreset::formant
                    ? voice_experiment::Vocoder::formant : voice_experiment::Vocoder::psola;
                const auto params = read_phoneme_controls(selection.tools_preset);
                const auto config = formant_config(selection.formant_preset);
                const auto* config_voice = vocoder == voice_experiment::Vocoder::formant ? &config : nullptr;
                if (selection.rhythm) {
                    err = render_rhythm(*slot, selection, vocoder, params, pending, sequence, config_voice);
                } else {
                    const auto result = voice_experiment::render_tools(
                        vocoder, phrase.text.data(), params, slot->storage, yield_vocoder, nullptr,
                        &phrase.visemes, config_voice);
                    err = result.ok ? ESP_OK : ESP_FAIL;
                    if (err == ESP_OK) phrase.audio = {slot->storage.first(result.samples), 16000};
                }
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
            if (err == ESP_OK && selection.panel_fx) {
                const auto fx_started = esp_timer_get_time();
                if (phrase.audio.sample_rate_hz != 16000 ||
                    !voice::apply_panel_fx(slot->storage.first(phrase.audio.samples.size()))) {
                    err = ESP_FAIL;
                } else {
                    ESP_LOGI(kTag, "FLG+CHORUS render_us=%" PRId64 " frames=%zu",
                             esp_timer_get_time() - fx_started, phrase.audio.samples.size());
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
                set_render_state(false, selection);
                // A selection change can interrupt the retry delay.
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
                continue;
            }
            if (selection.engine == voice::Engine::pico && err == ESP_OK) {
                build_pico_mouth_timeline(phrase);
            } else if (selection.engine != voice::Engine::tinyttstools || err != ESP_OK) {
                phrase.visemes.clear();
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
            set_render_state(false, selection);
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
        if (xTaskCreatePinnedToCore(produce, "vox_prepare", kProducerStackBytes, nullptr, tskIDLE_PRIORITY + 1,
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
                         voice::ToolsPreset tools_preset, std::uint32_t controls_revision,
                         std::optional<voice_experiment::RhythmConfig> rhythm, std::size_t formant_preset, bool panel_fx)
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
            }, engine, tools_preset, controls_revision, rhythm, formant_preset, panel_fx)) {
            return false;
        }
        rhythm_preparation = rhythm && !rhythm_supported(ready.selection())
            ? voice_experiment::PlanStatus::unsupported_engine : voice_experiment::PlanStatus::ok;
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

voice_experiment::PlanStatus phrase_bank::rhythm_status()
{
    const std::lock_guard lock(ready_mutex);
    return rhythm_preparation;
}

phrase_bank::RenderState phrase_bank::render_state()
{
    RenderState state;
    state.thinking = rendering.load(std::memory_order_acquire);
    if (state.thinking) {
        state.engine = static_cast<voice::Engine>(rendering_engine.load(std::memory_order_relaxed));
        state.tools_preset = static_cast<voice::ToolsPreset>(
            rendering_tools_preset.load(std::memory_order_relaxed));
    }
    return state;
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
