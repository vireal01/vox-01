#include "experiment_tiny.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "TinyTTS.h"

namespace voice_experiment {

TinyResult render_tiny(TinyAssets assets, std::string_view text, float rate,
                       std::span<std::int16_t> output) {
    if (assets.weights.empty() || assets.dictionary.empty() || text.empty() || output.empty() ||
        !std::isfinite(rate) || rate < 0.5f || rate > 2.0f) return {};
    tinytts::TinyTTS engine;
    engine.setWeights(assets.weights.data(), assets.weights.size());
    engine.setDictionary(assets.dictionary.data(), assets.dictionary.size());
    if (!assets.dictionary_model.empty()) {
        engine.setDictionaryModel(assets.dictionary_model.data(), assets.dictionary_model.size());
    }
    engine.setLengthScale(1.0f / rate);
    std::size_t used = 0;
    bool invalid = false;
    const bool ready = engine.begin([&](const float* samples, std::size_t count) {
        if (!samples || count > output.size() - used) { invalid = true; return; }
        for (std::size_t i = 0; i < count; ++i) {
            if (!std::isfinite(samples[i])) { invalid = true; return; }
            output[used++] = static_cast<std::int16_t>(std::clamp(samples[i], -1.0f, 1.0f) * 32767.0f);
        }
    });
    if (!ready || engine.getAudioSampleRate() != 16000) return {};
    const bool success = engine.speak(std::string(text));
    engine.end();
    return {success && !invalid && used > 0, used};
}

}  // namespace voice_experiment
