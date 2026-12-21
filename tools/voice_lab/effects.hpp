#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace voice_lab {
constexpr int rate = 16000;
constexpr double tau = 2 * std::numbers::pi;

inline float sample_at(const std::vector<float>& audio, std::ptrdiff_t index) {
    return index >= 0 && static_cast<size_t>(index) < audio.size() ? audio[index] : 0;
}

inline void granular(std::vector<float>& audio, int grain_ms, int scatter_ms, double speed) {
    const auto source = audio;
    const int grain = grain_ms * (rate / 1000);
    const int hop = grain / 2;
    const int scatter = scatter_ms * (rate / 1000);
    std::vector<float> window(grain);
    for (int i = 0; i < grain; ++i)
        window[i] = 0.5 - 0.5 * std::cos(tau * i / grain);
    std::fill(audio.begin(), audio.end(), 0.0f);

    uint32_t seed = 1;
    const auto end = static_cast<std::ptrdiff_t>(audio.size());
    for (std::ptrdiff_t start = -hop; start < end; start += hop) {
        seed = seed * 1664525u + 1013904223u;
        const int offset = static_cast<int>((seed >> 8) % (2 * scatter + 1)) - scatter;
        double read = start + hop + offset + (std::max<std::ptrdiff_t>(0, -start) - hop) * speed;
        for (auto i = std::max<std::ptrdiff_t>(0, -start); i < grain && start + i < end; ++i) {
            const auto left = static_cast<std::ptrdiff_t>(std::floor(read));
            audio[start + i] += window[i] * std::lerp(sample_at(source, left),
                                                     sample_at(source, left + 1),
                                                     static_cast<float>(read - left));
            read += speed;
        }
    }
}

inline void frequency_shift(std::vector<float>& audio, double hz) {
    // Windowed Hilbert FIR for the quadrature channel. Center the real
    // and imaginary channels on the same input frame, padding with silence.
    constexpr int radius = 31;
    const auto source = audio;
    float taps[(radius + 1) / 2];
    for (int k = 1; k <= radius; k += 2)
        taps[k / 2] = 4 / (tau * k) * (0.54 + 0.46 * std::cos(tau * k / (2 * radius)));
    const double step = tau * hz / rate;
    for (size_t i = 0; i < audio.size(); ++i) {
        const auto center = static_cast<std::ptrdiff_t>(i);
        float quadrature = 0;
        for (int k = 1; k <= radius; k += 2)
            quadrature += taps[k / 2] * (sample_at(source, center - k) - sample_at(source, center + k));
        audio[i] = source[i] * std::cos(step * i) - quadrature * std::sin(step * i);
    }
}

inline double effect_control(const char* arg, double low, double high) {
    size_t used = 0;
    const double value = std::stod(arg, &used);
    if (arg[used] || !(value >= low && value <= high))
        throw std::runtime_error("Invalid effect control.");
    return value;
}

bool apply_daisy_effect(std::vector<float>& audio, std::string_view command, int count, char** args);

inline bool apply_effect(std::vector<float>& audio, std::string_view command, int count, char** args) {
    const auto number = [&](int index, double low, double high) {
        return effect_control(args[index], low, high);
    };
    if (command == "granular" && count == 3) {
        granular(audio, number(0, 10, 160), number(1, 0, 150), number(2, 0.5, 2));
    } else if (command == "frequency_shift" && count == 1) {
        frequency_shift(audio, number(0, -1000, 1000));
    } else if (command == "wavefold" && count == 1) {
        const auto drive = number(0, 1, 24);
        for (auto& sample : audio) {
            const auto cycle = sample * drive + 1;
            sample = 1 - std::abs(cycle - 4 * std::floor(cycle / 4) - 2);
        }
    } else if (command == "feedback_delay" && count == 2) {
        const auto delay = static_cast<size_t>(number(0, 5, 500) * rate / 1000);
        const auto feedback = number(1, 0, 95) / 100;
        // The wet signal starts with the first echo. Subsequent echoes
        // feed back through the same buffer for the duration of the clip.
        const auto offset = std::min(delay, audio.size());
        std::move_backward(audio.begin(), audio.end() - offset, audio.end());
        std::fill(audio.begin(), audio.begin() + offset, 0);
        for (size_t i = offset; i < audio.size(); ++i)
            audio[i] += audio[i - offset] * feedback;
    } else if (command == "amplitude_mod" && count == 2) {
        const auto step = tau * number(0, 0.5, 200) / rate;
        const auto depth = number(1, 0, 100) / 100;
        for (size_t i = 0; i < audio.size(); ++i)
            audio[i] *= 1 - depth * (0.5 - 0.5 * std::cos(step * i));
    } else if (command == "sample_hold" && count == 1) {
        const auto hold_rate = number(0, 100, rate);
        double phase = rate;
        float held = 0;
        for (auto& sample : audio) {
            if (phase >= rate) {
                held = sample;
                phase -= rate;
            }
            sample = held;
            phase += hold_rate;
        }
    } else if (command == "phase_distortion" && count == 2) {
        const auto step = tau * number(0, 0.5, 200) / rate;
        const auto depth = number(1, 0, 98) / 100;
        if (depth == 0) return true;
        float previous_input = 0;
        float previous_output = 0;
        for (size_t i = 0; i < audio.size(); ++i) {
            const float coefficient = depth * std::sin(step * i);
            const float input = audio[i];
            audio[i] = previous_input + coefficient * (input - previous_output);
            previous_input = input;
            previous_output = audio[i];
        }
    } else {
        return false;
    }
    return true;
}
}
