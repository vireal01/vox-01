#include "text_generator.hpp"

#include <algorithm>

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

extern const char kWeightsStart[] asm("_binary_stories260K_bin_start");
extern const char kWeightsEnd[] asm("_binary_stories260K_bin_end");
extern const char kTokenizerStart[] asm("_binary_tok512_bin_start");
extern const char kTokenizerEnd[] asm("_binary_tok512_bin_end");

}  // namespace
#endif

namespace {

struct TopicText {
    std::string_view opening;
    std::array<std::string_view, 3> fallback;
};

constexpr TopicText kTopicText[] = {
    {"The water flowed", {"Water darkened the stone.", "I remember water in the hall.",
                          "The water held a mirror to the sky."}},
    {"The air felt", {"The air smelled of rain.", "Air moved through the empty room.",
                      "A rush of air lifted the paper."}},
    {"The cold wind", {"The cold crept under the door.", "Cold settled in my hands.",
                       "The cold wind stripped leaves from the tree."}},
    {"The heat rose", {"Heat rose from the road.", "I felt the heat through the glass.",
                       "The heat stayed long after sunset."}},
    {"The light fell", {"A thin light crossed the floor.", "Light caught on the broken glass.",
                        "The light moved slowly up the wall."}},
    {"The darkness hid", {"Darkness folded around the house.", "I waited for my eyes to find the darkness.",
                          "The darkness grew deeper in the hall."}},
    {"The stone lay", {"The stone was warm in my hand.", "I left a stone beside the gate.",
                       "The stone carried the shape of the river."}},
    {"The fire burned", {"The fire bent toward the window.", "Fire painted the walls in gold.",
                         "The last fire went out before dawn."}},
    {"Time passed", {"Time moved slowly in that room.", "For a moment, time stood still.",
                     "Time wore the edges off the day."}},
    {"The memory made", {"A memory returned with the rain.", "That memory still feels close.",
                         "The memory faded as I tried to speak."}},
    {"The silence was", {"Silence filled the room after the bell.", "I listened to the silence.",
                         "The silence lasted until morning."}},
    {"The noise came", {"A low noise came through the wall.", "The noise rose and fell like a tide.",
                        "At dawn, the noise finally stopped."}},
    {"The empty space", {"A narrow space opened between us.", "The empty space held the sound.",
                         "There was just enough space to turn around."}},
    {"In the dream", {"In the dream, the sea was still.", "I dreamed of a door without a handle.",
                      "The dream ended before I reached the shore."}},
    {"The shadow moved", {"A shadow crossed the floor.", "My shadow reached the gate before I did.",
                          "The shadow stayed when the light moved."}},
    {"The void seemed", {"The void swallowed every echo.", "I spoke once into the void.",
                         "The void gave nothing back."}},
};
static_assert(std::size(kTopicText) == topics::kNames.size());
static_assert([] {
    for (const auto& entry : kTopicText) {
        for (const auto line : entry.fallback) {
            if (line.size() >= tinystories::Phrase{}.size()) {
                return false;
            }
        }
    }
    return true;
}());

}  // namespace

std::string_view text_generator::topic_opening(topics::Topic topic)
{
    return kTopicText[topics::index(topic)].opening;
}

tinystories::Phrase text_generator::fallback_phrase(topics::Topic topic, std::size_t sequence)
{
    const auto& lines = kTopicText[topics::index(topic)].fallback;
    const auto line = lines[sequence % lines.size()];
    tinystories::Phrase phrase{};
    std::copy(line.begin(), line.end(), phrase.begin());
    return phrase;
}

tinystories::Phrase text_generator::generate_phrase([[maybe_unused]] topics::Topic topic,
                                                       std::uint8_t max_words)
{
    if (max_words < 5) {
        const auto& lines = kTopicText[topics::index(topic)].fallback;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (std::count(lines[i].begin(), lines[i].end(), ' ') < max_words)
                return fallback_phrase(topic, i);
        }
        return {};
    }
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
    tinystories::Story story;
    const auto generated = model->generate(story, seed, [] { vTaskDelay(1); }, topic_opening(topic));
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
