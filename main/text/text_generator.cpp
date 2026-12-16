#include "text_generator.hpp"

#ifdef VOX_TINYSTORIES
#include <cinttypes>
#include <cstring>
#include <memory>
#include <new>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "tinystories";
constexpr auto kPsram = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr auto kInternal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
tinystories::Story story;

extern const char kWeightsStart[] asm("_binary_stories260K_bin_start");
extern const char kWeightsEnd[] asm("_binary_stories260K_bin_end");
extern const char kTokenizerStart[] asm("_binary_tok512_bin_start");
extern const char kTokenizerEnd[] asm("_binary_tok512_bin_end");

}  // namespace
#endif

std::span<const char* const> text_generator::sample_phrases()
{
    static constexpr const char* phrases[] = {
        "Hardware bring-up ready. Press BOOT to change the phrase.",
        "Patch cables are the shortest path between two ideas.",
        "Every voice starts with a little bit of air.",
        "Signal check complete. The next patch is yours.",
    };
    return phrases;
}

tinystories::Phrase text_generator::generate_phrase()
{
#ifdef VOX_TINYSTORIES
    const auto checkpoint_size = reinterpret_cast<std::uintptr_t>(kWeightsEnd) -
                                 reinterpret_cast<std::uintptr_t>(kWeightsStart);
    if (checkpoint_size != tinystories::kCheckpointBytes) {
        ESP_LOGW(kTag, "Unexpected TinyStories checkpoint size");
        return {};
    }
    const auto started = esp_timer_get_time();
    const auto psram_before = heap_caps_get_free_size(kPsram);
    const auto internal_before = heap_caps_get_free_size(kInternal);
    std::unique_ptr<void, decltype(&heap_caps_free)> checkpoint(
        heap_caps_malloc(tinystories::kCheckpointBytes, kPsram), heap_caps_free);
    std::unique_ptr<void, decltype(&heap_caps_free)> workspace(
        heap_caps_malloc(sizeof(tinystories::Model), kPsram), heap_caps_free);
    if (!checkpoint || !workspace) {
        ESP_LOGW(kTag, "Insufficient PSRAM for TinyStories");
        return {};
    }

    // IDF binary symbols are byte-aligned. Copy into aligned, cacheable PSRAM.
    auto* weights = static_cast<float*>(checkpoint.get());
    std::memcpy(weights, kWeightsStart, tinystories::kCheckpointBytes);
    auto* model = new (workspace.get()) tinystories::Model;
    const auto tokenizer_size = reinterpret_cast<std::uintptr_t>(kTokenizerEnd) -
                                reinterpret_cast<std::uintptr_t>(kTokenizerStart);
    if (!model->load({weights, tinystories::kCheckpointBytes / sizeof(float)},
                     {kTokenizerStart, tokenizer_size})) {
        ESP_LOGW(kTag, "Invalid TinyStories checkpoint or tokenizer");
        return {};
    }

    const auto setup = esp_timer_get_time() - started;
    const auto seed = esp_random();
    const auto generated = model->generate(story, seed, [] { vTaskDelay(1); });
    const auto elapsed = esp_timer_get_time() - started - setup;
    const auto psram_active = heap_caps_get_free_size(kPsram);
    const auto internal_active = heap_caps_get_free_size(kInternal);
    workspace.reset();
    checkpoint.reset();
    ESP_LOGI(kTag, "Seed %" PRIu32 ", setup %" PRId64 " ms, inference %" PRId64
             " ms, %u sampled tokens, %u forward passes, %.2f forward passes/s",
             seed, setup / 1000, elapsed / 1000, generated.sampled, generated.steps,
             elapsed > 0 ? 1e6 * generated.steps / elapsed : 0.0);
    ESP_LOGI(kTag, "Story context %u tokens, dropped %u old tokens",
             generated.context, generated.dropped);
    ESP_LOGI(kTag, "PSRAM free before/active/after: %zu/%zu/%zu B; internal: %zu/%zu/%zu B",
             psram_before, psram_active, heap_caps_get_free_size(kPsram),
             internal_before, internal_active, heap_caps_get_free_size(kInternal));
    if (!generated.phrase.front()) {
        ESP_LOGW(kTag, "TinyStories returned no phrase");
    }
    return generated.phrase;
#else
    return {};
#endif
}
