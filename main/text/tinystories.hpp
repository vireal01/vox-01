#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace tinystories {

// Sixty printable characters leave room below the PicoTTS input limit.
using Phrase = std::array<char, 61>;
inline constexpr int kContext = 128;
inline constexpr int kMaxTurnTokens = 32;
inline constexpr std::size_t kCheckpointBytes = 1'056'540;

// The session retains only tokens that made it into a completed sentence.
class Story {
    friend class Model;

    std::array<std::uint16_t, kContext> tokens_{};
    int size_ = 0;
};

struct Generation {
    Phrase phrase{};
    unsigned steps = 0;
    unsigned sampled = 0;
    unsigned context = 0;
    unsigned dropped = 0;
};

// FP32 inference for the pinned stories260K checkpoint and tok512 vocabulary.
class Model {
public:
    bool load(std::span<const float> checkpoint, std::span<const char> tokenizer);
    Generation generate(Story& story, std::uint32_t seed,
                        void (*between_tokens)() = nullptr,
                        std::string_view opening_prompt = {});

private:
    static constexpr int kDim = 64;
    static constexpr int kHidden = 172;
    static constexpr int kLayers = 5;
    static constexpr int kHeads = 8;
    static constexpr int kKvHeads = 4;
    static constexpr int kHead = kDim / kHeads;
    static constexpr int kKvDim = kHead * kKvHeads;
    static constexpr int kVocab = 512;

    const float* embedding_ = nullptr;
    const float* attention_norm_;
    const float* query_weights_;
    const float* key_weights_;
    const float* value_weights_;
    const float* attention_output_;
    const float* feed_forward_norm_;
    const float* gate_weights_;
    const float* down_weights_;
    const float* up_weights_;
    const float* final_norm_;
    std::array<std::string_view, kVocab> pieces_;
    float keys_[kLayers][kContext][kKvDim];
    float values_[kLayers][kContext][kKvDim];
    float logits_[kVocab];
    float hidden_[kDim];
    float normalized_[kDim];
    float projection_[kDim];
    float query_[kDim];
    float gate_[kHidden];
    float up_[kHidden];
    float attention_[kContext];

    bool append_prompt(Story& story, std::string_view prompt) const;
    void forward(int token, int position);
    int sample(std::uint32_t& seed, bool starts_sentence, bool allow_eos) const;
};

}  // namespace tinystories
