#include "panel_fx.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

#include "Effects/chorus.h"
#include "Effects/flanger.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr int kRate = 16000;
constexpr float kEdgeFrames = 48.0F;

template <class Effect>
void stage(Effect& effect, std::span<std::int16_t> pcm, float* wet)
{
    float peak = 0.0F;
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        const float envelope = std::min({1.0F, i / kEdgeFrames, (pcm.size() - 1 - i) / kEdgeFrames});
        wet[i] = effect.Process(pcm[i] / 32768.0F) * envelope;
        peak = std::max(peak, std::abs(wet[i]));
        if ((i & 4095) == 4095) vTaskDelay(1);
    }
    const float gain = 32767.0F * (peak > 0.95F ? 0.95F / peak : 1.0F);
    for (std::size_t i = 0; i < pcm.size(); ++i)
        pcm[i] = std::lround(wet[i] * gain);
}

struct Effects {
    daisysp::Flanger flanger;
    daisysp::ChorusEngine chorus;
};
}

bool voice::apply_panel_fx(std::span<std::int16_t> pcm)
{
    if (pcm.empty()) return true;
    const auto release = [](void* memory) { heap_caps_free(memory); };
    const std::unique_ptr<float, decltype(release)> wet(
        static_cast<float*>(heap_caps_malloc(pcm.size() * sizeof(float), MALLOC_CAP_SPIRAM)), release);
    // The pinned DaisySP oscillators read their previous direction during Init.
    // Allocate zeroed state for every phrase, including the first one.
    const std::unique_ptr<void, decltype(release)> storage(
        heap_caps_calloc(1, sizeof(Effects), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), release);
    if (!wet || !storage) return false;

    auto& fx = *std::construct_at(static_cast<Effects*>(storage.get()));
    fx.flanger.Init(kRate);
    fx.flanger.SetDelayMs(2.8F);
    fx.flanger.SetLfoFreq(0.35F);
    fx.flanger.SetLfoDepth(0.75F);
    fx.flanger.SetFeedback(0.60F);
    stage(fx.flanger, pcm, wet.get());

    fx.chorus.Init(kRate);
    fx.chorus.SetDelayMs(16.0F);
    fx.chorus.SetLfoFreq(0.35F);
    fx.chorus.SetLfoDepth(0.75F);
    fx.chorus.SetFeedback(0.20F);
    stage(fx.chorus, pcm, wet.get());
    std::destroy_at(&fx);
    return true;
}
