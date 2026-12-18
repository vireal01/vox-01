#include "experiment_engine.hpp"

namespace voice_experiment {

RenderResult render(Engine engine, std::string_view text, Controls controls,
                    std::span<std::int16_t> output, TinyAssets tiny_assets,
                    std::span<const PhonemeParams> phonemes) {
    switch (engine) {
    case Engine::tiny: {
        if (!phonemes.empty()) return {};
        const auto result = render_tiny(tiny_assets, text, controls.rate, output);
        return {result.ok, result.samples};
    }
    case Engine::phoneme:
        if (!phonemes.empty()) return {};
        return render_tools(Vocoder::phoneme, text, 0, controls.rate, output);
    case Engine::psola:
        return render_tools(Vocoder::psola, text, controls.pitch_hz, controls.rate, output, phonemes);
    case Engine::formant:
        return render_tools(Vocoder::formant, text, controls.pitch_hz, controls.rate, output, phonemes);
    }
    return {};
}

}  // namespace voice_experiment
