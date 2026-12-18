#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace voice_experiment {

enum class Vocoder { formant, psola, phoneme };

struct PhonemeParams {
    float pitch_hz = 0;
    float speed = 1;
    std::uint16_t duration_ms = 0;
};

struct RenderResult {
    bool ok = false;
    std::size_t samples = 0;
};

// The result is mono PCM16 at 16 kHz. A duration override replaces speed for
// that phoneme. Empty overrides apply pitch_hz and speed to the whole phrase.
RenderResult render_tools(Vocoder vocoder, std::string_view text, float pitch_hz,
                          float speed, std::span<std::int16_t> output,
                          std::span<const PhonemeParams> overrides = {});

// Synchronous producer API. Call from a synthesis task, never an audio DMA
// callback. The sink may block for backpressure and returns false to cancel.
// Values are sampled once immediately before each phoneme is rendered.
using ControlReader = PhonemeParams (*)(void* context, std::size_t index, const char* phoneme);
using PcmWriter = bool (*)(void* context, std::span<const std::int16_t> pcm);
struct StreamResult {
    bool ok = false;
    bool cancelled = false;
    std::size_t phonemes = 0;
    std::size_t samples = 0;
};
StreamResult stream_tools(Vocoder vocoder, std::string_view text, ControlReader controls,
                          PcmWriter writer, void* context);

}  // namespace voice_experiment
