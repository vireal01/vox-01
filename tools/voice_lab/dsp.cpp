#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "effects.hpp"

extern "C" {
#include "codec2.h"
#include "soundpipe.h"
}

#define VOCLIB_IMPLEMENTATION
#include "voclib.h"

namespace {
constexpr int lpc_rate = 32000;
struct Mode { int id; int bitrate; };
constexpr Mode modes[] = {
    {CODEC2_MODE_3200, 3200}, {CODEC2_MODE_2400, 2400}, {CODEC2_MODE_1600, 1600},
    {CODEC2_MODE_1400, 1400}, {CODEC2_MODE_1300, 1300}, {CODEC2_MODE_1200, 1200},
    {CODEC2_MODE_700C, 700},
};

std::vector<float> read_input() {
    std::vector<float> input;
    float block[4096];
    while (const size_t count = std::fread(block, sizeof(float), 4096, stdin)) {
        input.insert(input.end(), block, block + count);
    }
    if (input.empty() || std::ferror(stdin)) throw std::runtime_error("Missing DSP PCM.");
    return input;
}

void vocode(std::vector<float>& audio, char** args) {
    const auto bands = std::stoi(args[0]);
    const auto filters = std::stoi(args[1]);
    const auto shift = std::stof(args[3]);
    const auto kind = std::stoi(args[4]);
    const auto pitch = std::stof(args[5]);
    const auto rate = std::stoi(args[6]);
    auto vocoder = std::make_unique<voclib_instance>();
    if (bands < 4 || bands > VOCLIB_MAX_BANDS || filters < 1 ||
        filters > VOCLIB_MAX_FILTERS_PER_BAND ||
        !voclib_initialize(vocoder.get(), bands, filters, rate, 1) ||
        !voclib_set_reaction_time(vocoder.get(), std::stof(args[2])) ||
        !voclib_set_formant_shift(vocoder.get(), shift)) {
        throw std::runtime_error("Invalid voclib parameters.");
    }
    std::vector<float> carrier(audio.size());
    double phase = 0;
    uint32_t noise = 1;
    for (auto& sample : carrier) {
        if (kind == 2) {
            noise = noise * 1664525u + 1013904223u;
            sample = (noise >> 8) / 8388608.0f - 1.0f;
        } else {
            sample = kind == 0 ? 2 * phase - 1 : (phase < 0.25 ? 1 : -1);
            phase += pitch / rate;
            phase -= std::floor(phase);
        }
    }
    if (!voclib_process(vocoder.get(), carrier.data(), audio.data(), audio.data(), audio.size()))
        throw std::runtime_error("voclib processing failed.");
}

void roundtrip_codec(std::vector<float>& audio, int id) {
    using Codec = std::unique_ptr<CODEC2, decltype(&codec2_destroy)>;
    Codec encoder(codec2_create(id), codec2_destroy), decoder(codec2_create(id), codec2_destroy);
    if (!encoder || !decoder) throw std::runtime_error("Codec2 mode unavailable.");
    const size_t frame = codec2_samples_per_frame(encoder.get());
    std::vector<short> pcm(frame);
    std::vector<unsigned char> bits(codec2_bytes_per_frame(encoder.get()));
    for (size_t offset = 0; offset < audio.size(); offset += frame) {
        const size_t remaining = std::min(frame, audio.size() - offset);
        std::fill(pcm.begin(), pcm.end(), 0);
        for (size_t i = 0; i < remaining; ++i)
            pcm[i] = std::lround(std::clamp(audio[offset + i], -1.0f, 1.0f) * 32767);
        codec2_encode(encoder.get(), bits.data(), pcm.data());
        codec2_decode(decoder.get(), pcm.data(), bits.data());
        for (size_t i = 0; i < remaining; ++i) audio[offset + i] = pcm[i] / 32768.0f;
    }
}

void lpc_roundtrip(std::vector<float>& audio, int frame) {
    // openlpc analyzes a 1.5-frame window in a 1000-sample static buffer.
    if (frame < 128 || frame > 640) throw std::runtime_error("Invalid LPC frame size.");
    sp_data soundpipe{};
    soundpipe.sr = lpc_rate;
    sp_lpc* lpc = nullptr;
    sp_lpc_create(&lpc);
    sp_lpc_init(&soundpipe, lpc, frame);
    const size_t delay = frame * 4;
    for (size_t i = 0; i < audio.size() + delay; ++i) {
        float in = i < audio.size() ? std::clamp(audio[i], -1.0f, 1.0f) : 0;
        float out = 0;
        sp_lpc_compute(&soundpipe, lpc, &in, &out);
        if (i >= delay) audio[i - delay] = out;
    }
    sp_lpc_destroy(&lpc);
}
}

int main(int argc, char** argv) try {
    const std::string_view command = argc > 1 ? argv[1] : "";
    if (command == "modes") {
        for (const auto& mode : modes) {
            if (auto* codec = codec2_create(mode.id)) {
                std::cout << mode.id << ' ' << mode.bitrate << '\n';
                codec2_destroy(codec);
            }
        }
        return 0;
    }
    auto audio = read_input();
    if (command == "voclib" && argc == 9) vocode(audio, argv + 2);
    else if (command == "codec2" && argc == 3) roundtrip_codec(audio, std::stoi(argv[2]));
    else if (command == "lpc" && argc == 3) lpc_roundtrip(audio, std::stoi(argv[2]));
    else if (!voice_lab::apply_effect(audio, command, argc - 2, argv + 2) &&
             !voice_lab::apply_daisy_effect(audio, command, argc - 2, argv + 2))
        throw std::runtime_error("Invalid DSP command.");
    for (const float sample : audio)
        if (!std::isfinite(sample)) throw std::runtime_error("DSP returned non-finite audio.");
    return std::fwrite(audio.data(), sizeof(float), audio.size(), stdout) == audio.size() ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
