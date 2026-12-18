#include "experiment_tools.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "TinyTTSTools/Basic/Tokenizer.h"
#include "TinyTTSTools/Basic/StringUtils.h"
#include "TinyTTSTools/G2P/G2PDictionaryAndRulesModel.h"
#include "TinyTTSTools/Vocoder/FormantVocoder.h"
#include "TinyTTSTools/SoundDictionary/ArpabetWAVDictionary.h"
#include "TinyTTSTools/Vocoder/PSOLAVocoder.h"
#include "TinyTTSTools/Vocoder/PhonemeVocoder.h"

namespace voice_experiment {
namespace {

class PcmSink final : public Print {
public:
    static constexpr std::size_t kSamplesBetweenYields = 1024;

    PcmSink(std::span<std::int16_t> output, unsigned copies,
            RenderYield yield = nullptr, void* yield_context = nullptr)
        : output_(output), copies_(copies), yield_(yield), yield_context_(yield_context) {}

    size_t write(const uint8_t* bytes, size_t size) override {
        if (size % sizeof(std::int16_t) || size / sizeof(std::int16_t) >
                (output_.size() - used_) / copies_) {
            overflow_ = true;
            return 0;
        }
        for (std::size_t i = 0; i < size; i += sizeof(std::int16_t)) {
            std::int16_t sample;
            std::memcpy(&sample, bytes + i, sizeof(sample));
            for (unsigned j = 0; j < copies_; ++j) output_[used_++] = sample;
        }
        if (yield_) {
            samples_since_yield_ += size / sizeof(std::int16_t) * copies_;
            if (samples_since_yield_ >= kSamplesBetweenYields) {
                samples_since_yield_ %= kSamplesBetweenYields;
                yield_(yield_context_);
            }
        }
        return size;
    }

    std::size_t samples() const { return used_; }
    bool overflow() const { return overflow_; }
private:
    std::span<std::int16_t> output_;
    unsigned copies_;
    RenderYield yield_;
    void* yield_context_;
    std::size_t used_ = 0;
    std::size_t samples_since_yield_ = 0;
    bool overflow_ = false;
};

bool valid(PhonemeParams p) {
    return std::isfinite(p.pitch_hz) && p.pitch_hz >= 0 &&
           std::isfinite(p.speed) && p.speed >= 0.5f && p.speed <= 2.0f &&
           std::isfinite(p.volume) && p.volume >= 0 && p.volume <= 1 &&
           std::isfinite(p.voicing) && p.voicing >= 0 && p.voicing <= 1 &&
           std::isfinite(p.f0_start_ratio) && p.f0_start_ratio > 0 &&
           std::isfinite(p.f0_mid_ratio) && p.f0_mid_ratio > 0 &&
           std::isfinite(p.f0_end_ratio) && p.f0_end_ratio > 0;
}

std::vector<std::string> convert(std::string_view text) {
    G2PDictionaryAndRulesModel g2p;
    std::vector<std::string> phonemes;
    for (const auto& word : Tokenizer::tokenize(std::string(text))) {
        if (word == ".") { phonemes.emplace_back("SIL"); continue; }
        const auto parts = StringUtils::split(g2p.wordToPhonemes(word), ' ');
        phonemes.insert(phonemes.end(), parts.begin(), parts.end());
        phonemes.emplace_back("SP");
    }
    return phonemes;
}

RenderResult render(VocoderBase& synth, PcmSink& sink, std::string_view text,
                    PhonemeParams phrase, std::span<const PhonemeParams> overrides,
                    VisemeTimeline* timeline) {
    const auto phonemes = convert(text);
    if (phonemes.empty() || (!overrides.empty() && overrides.size() != phonemes.size())) return {};
    std::vector<PhonemeSynthesisParams> params;
    params.reserve(phonemes.size());
    for (std::size_t i = 0; i < phonemes.size(); ++i) {
        const auto p = overrides.empty() ? phrase : overrides[i];
        if (!valid(p)) return {};
        PhonemeSynthesisParams native;
        native.pitchHz = p.pitch_hz;
        native.speed = p.speed;
        native.durationMs = p.duration_ms;
        native.volume = p.volume;
        native.voicing = p.voicing;
        native.f0StartRatio = p.f0_start_ratio;
        native.f0MidRatio = p.f0_mid_ratio;
        native.f0EndRatio = p.f0_end_ratio;
        params.push_back(native);
    }
    bool success = true;
    if (timeline) timeline->clear();
    for (std::size_t i = 0; i < phonemes.size(); ++i) {
        if (timeline && !timeline->append(static_cast<std::uint32_t>(sink.samples()), viseme_for(phonemes[i]))) {
            timeline->clear();
            timeline = nullptr;
        }
        // This is the same per-phone call sequence used by VocoderBase's
        // sayPhonemesWithParams() implementation. It preserves the production
        // renderer state and captures boundaries from its actual output.
        if (!synth.sayPhoneme(PhonemeType::ARPAbet, phonemes[i], sink, params[i])) success = false;
    }
    if (timeline) timeline->append(static_cast<std::uint32_t>(sink.samples()), Viseme::closed);
    return {success && !sink.overflow() && sink.samples() > 0, sink.samples()};
}

class StreamSink final : public Print {
public:
    StreamSink(PcmWriter writer, void* context, unsigned copies)
        : writer_(writer), context_(context), copies_(copies) {}
    size_t write(const uint8_t* bytes, size_t size) override {
        if (stopped_ || size % sizeof(std::int16_t)) { stopped_ = true; return 0; }
        for (std::size_t i = 0; i < size; i += sizeof(std::int16_t)) {
            std::int16_t sample;
            std::memcpy(&sample, bytes + i, sizeof(sample));
            for (unsigned j = 0; j < copies_; ++j) {
                chunk_[used_++] = sample;
                if (used_ == chunk_.size() && !flush()) return 0;
            }
        }
        return size;
    }
    bool flush() {
        if (!used_) return !stopped_;
        if (!writer_(context_, std::span<const std::int16_t>(chunk_.data(), used_))) {
            stopped_ = true; used_ = 0; return false;
        }
        samples_ += used_; used_ = 0; return true;
    }
    bool stopped() const { return stopped_; }
    std::size_t samples() const { return samples_; }
private:
    PcmWriter writer_;
    void* context_;
    unsigned copies_;
    std::array<std::int16_t, 160> chunk_{};  // 10 ms at 16 kHz.
    std::size_t used_ = 0;
    std::size_t samples_ = 0;
    bool stopped_ = false;
};

StreamResult stream(VocoderBase& synth, StreamSink& sink, std::string_view text,
                    ControlReader controls, void* context) {
    // Bound input before G2P; the upstream vocoders allocate their own
    // per-phoneme working buffers, so this does not bound total heap usage.
    if (text.empty() || text.size() > 127) return {};
    const auto phonemes = convert(text);
    if (phonemes.empty() || phonemes.size() > 256) return {};
    StreamResult result;
    for (std::size_t i = 0; i < phonemes.size(); ++i) {
        const auto p = controls(context, i, phonemes[i].c_str());
        if (!valid(p)) return result;
        PhonemeSynthesisParams native;
        native.pitchHz = p.pitch_hz;
        native.speed = p.speed;
        native.durationMs = p.duration_ms;
        native.volume = p.volume;
        native.voicing = p.voicing;
        native.f0StartRatio = p.f0_start_ratio;
        native.f0MidRatio = p.f0_mid_ratio;
        native.f0EndRatio = p.f0_end_ratio;
        if (!synth.sayPhoneme(PhonemeType::ARPAbet, phonemes[i], sink, native)) return result;
        if (!sink.flush()) { result.cancelled = true; result.samples = sink.samples(); return result; }
        ++result.phonemes;
    }
    result.ok = true;
    result.samples = sink.samples();
    return result;
}

}  // namespace

RenderResult render_tools(Vocoder vocoder, std::string_view text, float pitch_hz,
                          float speed, std::span<std::int16_t> output,
                          std::span<const PhonemeParams> overrides,
                          VisemeTimeline* visemes) {
    const PhonemeParams phrase{pitch_hz, speed, 0};
    if (text.empty() || output.empty() || !valid(phrase)) return {};
    if (vocoder == Vocoder::formant) {
        PcmSink sink(output, 1);
        FormantVocoder synth(16000);
        return render(synth, sink, text, phrase, overrides, visemes);
    }
    if (vocoder == Vocoder::phoneme) {
        if (!overrides.empty() || pitch_hz != 0) return {};
        PcmSink sink(output, 2);
        PhonemeVocoder synth(ArpabetWAVDictionary);
        const auto phonemes = convert(text);
        if (phonemes.empty()) return {};
        std::string sequence;
        for (const auto& phoneme : phonemes) {
            if (!sequence.empty()) sequence += ' ';
            sequence += phoneme;
        }
        PhonemeSynthesisParams params;
        params.speed = speed;
        const bool ok = synth.sayPhoneme(PhonemeType::ARPAbet, sequence, sink, params);
        return {ok && !sink.overflow() && sink.samples() > 0, sink.samples()};
    }
    if (vocoder == Vocoder::psola) {
        PcmSink sink(output, 2);
        PSOLAVocoder synth(ArpabetWAVDictionary);
        return render(synth, sink, text, phrase, overrides, visemes);
    }
    return {};
}

RenderResult render_tools(Vocoder vocoder, std::string_view text,
                          PhonemeParams params, std::span<std::int16_t> output,
                          RenderYield yield, void* yield_context, VisemeTimeline* visemes) {
    if (text.empty() || output.empty() || !valid(params)) return {};
    if (vocoder == Vocoder::formant) {
        PcmSink sink(output, 1, yield, yield_context);
        FormantVocoder synth(16000);
        return render(synth, sink, text, params, {}, visemes);
    }
    if (vocoder == Vocoder::psola) {
        PcmSink sink(output, 2, yield, yield_context);
        PSOLAVocoder synth(ArpabetWAVDictionary);
        return render(synth, sink, text, params, {}, visemes);
    }
    return {};
}

}  // namespace voice_experiment

voice_experiment::StreamResult voice_experiment::stream_tools(
    Vocoder vocoder, std::string_view text, ControlReader controls, PcmWriter writer, void* context) {
    if (!controls || !writer) return {};
    if (vocoder == Vocoder::formant) {
        StreamSink sink(writer, context, 1);
        FormantVocoder synth(16000);
        return stream(synth, sink, text, controls, context);
    }
    if (vocoder == Vocoder::psola) {
        StreamSink sink(writer, context, 2);
        PSOLAVocoder synth(ArpabetWAVDictionary);
        return stream(synth, sink, text, controls, context);
    }
    // PhonemeVocoder needs the full sequence to preserve its transitions.
    return {};
}
