#pragma once

#include "experiment_tiny.hpp"
#include "experiment_tools.hpp"

namespace voice_experiment {

enum class Engine { tiny, psola, formant, phoneme };
struct Controls { float pitch_hz = 120.0f; float rate = 1.0f; };
struct Capabilities { bool pitch; bool rate; bool individual_phonemes; };
constexpr Capabilities capabilities(Engine engine) {
    return engine == Engine::tiny ? Capabilities{false, true, false}
         : engine == Engine::phoneme ? Capabilities{false, true, false}
                                      : Capabilities{true, true, true};
}

// Snapshots all controls for this render; unsupported TinyTTS pitch is not
// applied. Results are borrowed mono PCM16 samples at 16 kHz.
RenderResult render(Engine engine, std::string_view text, Controls controls,
                    std::span<std::int16_t> output, TinyAssets tiny_assets = {},
                    std::span<const PhonemeParams> phonemes = {});

}  // namespace voice_experiment
