#include "pico.hpp"
#include "controls.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <type_traits>

#include "TinyTTSTools/SoundDictionary/ArpabetWAVDictionary.h"
#include "TinyTTSTools/SoundDictionary/DiphoneWAVDictionary.h"
#include "TinyTTSTools/Vocoder/DiphoneVocoder.h"
#include "TinyTTSTools/Vocoder/PhonemeVocoder.h"
#include "audio/formant_presets.hpp"
#include "text/procedural.hpp"
#include "text/topic.hpp"
#include "transport/wav_header.hpp"

namespace {
using namespace voice_experiment;
constexpr std::uint32_t sample_rate = 16000;
constexpr std::size_t max_frames = 30 * sample_rate;

template<class T>
void json_value(T value) {
    if constexpr (std::is_floating_point_v<T>) {
        // Shortest decimal that round-trips the native float. Slider metadata
        // uses double literals, while config defaults and presets use floats.
        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
        std::cout.write(buffer, result.ptr - buffer);
    } else if constexpr (std::is_same_v<T, bool>) {
        std::cout << (value ? "true" : "false");
    } else {
        std::cout << static_cast<int>(value);
    }
}

struct Fields {
    bool first = true;
    bool metadata = true;

    void operator()(const char* group, const char* key, auto& value, auto min, auto max, auto step) {
        if (!first) std::cout << ',';
        first = false;
        if (metadata) {
            std::cout << "{\"key\":" << std::quoted(key)
                      << ",\"group\":" << std::quoted(group) << ",\"min\":";
            json_value(min);
            std::cout << ",\"max\":";
            json_value(max);
            std::cout << ",\"step\":";
            json_value(step);
            std::cout << ",\"integral\":";
            json_value(!std::is_floating_point_v<std::remove_reference_t<decltype(value)>>);
            std::cout << ",\"default\":";
            json_value(value);
            std::cout << '}';
        } else {
            std::cout << std::quoted(key) << ':';
            json_value(value);
        }
    }
};

void schema() {
    FormantVoiceConfig voice;
    PhonemeParams phone;
    RhythmConfig rhythm;
    Concatenation concat;
    speech::SynthesisConfig pico;
    std::cout << "{\"formant\":[";
    formant_fields(voice, Fields{});
    std::cout << "],\"phone\":[";
    phone_fields(phone, Fields{});
    std::cout << "],\"concat\":[";
    concat_fields(concat, Fields{});
    std::cout << "],\"pico\":[";
    pico_fields(pico, Fields{});
    std::cout << "],\"rhythm\":[";
    rhythm_fields(rhythm, Fields{});
    std::cout << "],\"presets\":{";
    bool first = true;
    for (const auto& [name, config] : formant_presets) {
        if (!first) std::cout << ',';
        first = false;
        auto values = *config;
        std::cout << std::quoted(name) << ":{";
        formant_fields(values, Fields{.metadata = false});
        std::cout << '}';
    }
    std::cout << "},\"panelPresets\":{";
    for (std::size_t i = 0; i < voice::kFormantPresets.size(); ++i) {
        if (i) std::cout << ',';
        const auto& preset = voice::kFormantPresets[i];
        const auto name = "0" + std::to_string(i + 1) + " " + std::string(preset.name);
        std::cout << std::quoted(name) << ":{\"mouthScale\":";
        json_value(preset.mouth_scale);
        std::cout << ",\"throatScale\":";
        json_value(preset.throat_scale);
        std::cout << ",\"spectralTilt\":";
        json_value(preset.spectral_tilt);
        std::cout << ",\"voicing\":";
        json_value(preset.audition_voicing);
        std::cout << '}';
    }
    std::cout << "},\"modifiers\":[";
    for (unsigned id = 0; id < modifiers.size(); ++id) {
        if (id) std::cout << ',';
        std::cout << "{\"label\":" << std::quoted(modifiers[id])
                  << ",\"formant\":" << (supports_modifier(id, true, false) ? "true" : "false")
                  << ",\"psola\":" << (supports_modifier(id, false, false) ? "true" : "false")
                  << ",\"rhythm\":" << (supports_modifier(id, true, true) ? "true" : "false") << '}';
    }
    std::cout << "]}\n";
}

struct Arguments {
    std::map<std::string, std::string, std::less<>> values;

    auto reader(std::string prefix = {}) {
        return [this, prefix = std::move(prefix)](const char*, const char* key,
                                                   auto& field, auto lo, auto hi, auto) {
            const auto arg = values.find(prefix + key);
            if (arg == values.end()) return;
            using Type = std::remove_reference_t<decltype(field)>;
            // Parse against decimal UI bounds, then convert to the native type.
            double parsed = 0;
            const auto& input = arg->second;
            const auto status = std::from_chars(input.data(), input.data() + input.size(), parsed);
            if (status.ec != std::errc{} || status.ptr != input.data() + input.size() ||
                !std::isfinite(parsed) || parsed < lo || parsed > hi ||
                (!std::is_floating_point_v<Type> && std::trunc(parsed) != parsed)) {
                throw std::runtime_error("Invalid value for " + arg->first);
            }
            field = static_cast<Type>(parsed);
            values.erase(arg);
        };
    }

    void check_empty() const {
        if (!values.empty()) throw std::runtime_error("Unsupported control: " + values.begin()->first);
    }
};

void print_phones(const std::vector<std::string>& phones) {
    std::cout << '[';
    for (std::size_t i = 0; i < phones.size(); ++i) {
        if (i) std::cout << ',';
        std::cout << std::quoted(phones[i]);
    }
    std::cout << "]\n";
}

const char* plan_error(PlanStatus status) {
    switch (status) {
        case PlanStatus::unsupported_word: return "Phrase contains a word or phoneme unsupported by Rhythm.";
        case PlanStatus::no_fit: return "Phrase does not fit the grid. Try more beats, a different pattern or a different BPM.";
        case PlanStatus::capacity_exceeded: return "Phrase or rhythm exceeds the render limits.";
        default: return "Invalid rhythm settings.";
    }
}

template<class Synth>
RenderResult render_units(Synth& synth, const Concatenation& settings, std::string_view text,
                          std::span<std::int16_t> pcm) {
    synth.setCrossFade(settings.crossfade);
    synth.setCrossFadeDuration(settings.crossfade_ms);
    synth.setFadeOutDuration(settings.fadeout_ms);
    return render_concatenated(synth, synth.sampleRate(), text,
        {.pitch_hz = settings.unit_pitch_hz, .speed = settings.speed,
         .duration_ms = settings.unit_duration_ms, .volume = settings.volume}, pcm);
}

void generate_phrase(Arguments& args, std::string_view previous, bool rhythm, bool formant) {
    unsigned topic = 0;
    std::uint32_t seed = 0;
    auto read = args.reader();
    read("", "topic", topic, 0, topics::kNames.size() - 1, 1);
    read("", "seed", seed, 0, UINT32_MAX, 1);
    RhythmConfig config;
    if (rhythm) rhythm_fields(config, args.reader("rhythm."));
    args.check_empty();

    const auto profile = duration_profile(formant ? DurationEngine::formant : DurationEngine::psola);
    text_generator::Generator generator(seed);
    for (unsigned attempt = 0; attempt < 32; ++attempt) {
        const auto limit = static_cast<std::uint8_t>(5 - attempt / 8);
        const auto result = generator.generate(
            {.topic = static_cast<text_generator::PackId>(topic), .max_words = limit});
        if (result.status != text_generator::Status::ok || previous == result.text.data()) continue;
        if (rhythm) {
            AnalyzedPhrase phrase;
            SpeechPlan plan;
            if (analyze_phrase(result.text.data(), phrase) != PlanStatus::ok ||
                schedule(phrase, config, profile, sample_rate, max_frames, plan) != PlanStatus::ok)
                continue;
        }
        std::cout << std::quoted(result.text.data()) << '\n';
        return;
    }
    throw std::runtime_error(rhythm ? "No generated phrase fits this rhythm. Try more beats or a different pattern."
                                    : "No new phrase found for this topic. Try again.");
}

int run(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "schema") {
        schema();
        return 0;
    }
    if (argc < 5) throw std::runtime_error("Usage: render {render|phones|generate} ENGINE {free|rhythm} PICO_RESOURCES [key=value ...]");
    const std::string_view command = argv[1], engine = argv[2], mode = argv[3];
    const bool formant = engine == "formant", psola = engine == "psola", rhythm = mode == "rhythm";
    if (command != "render" && command != "phones" && command != "generate") throw std::runtime_error("Unknown command.");
    if (!formant && !psola && engine != "pico" && engine != "phoneme" && engine != "diphone")
        throw std::runtime_error("Unknown engine.");
    if ((!rhythm && mode != "free") || (rhythm && !formant && !psola))
        throw std::runtime_error("Rhythm requires Formant or PSOLA.");

    std::string text;
    char c;
    while (text.size() <= 511 && std::cin.get(c)) text += c;
    if ((command != "generate" && text.find_first_not_of(" \t\r\n") == text.npos) ||
        text.size() > 511 || text.find('\0') != text.npos)
        throw std::runtime_error("Enter a phrase of 1–511 UTF-8 bytes.");
    const auto started = std::chrono::steady_clock::now();

    Arguments args;
    for (int i = 5; i < argc; ++i) {
        const std::string param = argv[i];
        const auto sep = param.find('=');
        if (sep == param.npos || !args.values.emplace(param.substr(0, sep), param.substr(sep + 1)).second)
            throw std::runtime_error("Invalid or duplicate control.");
    }
    if (command == "generate") {
        generate_phrase(args, text, rhythm, formant);
        return 0;
    }
    AnalyzedPhrase analyzed;
    std::vector<std::string> phones;
    if (rhythm) {
        const auto status = analyze_phrase(text, analyzed);
        if (status != PlanStatus::ok) throw std::runtime_error(plan_error(status));
        for (const auto& phone : analyzed.phones) phones.emplace_back(phone.name());
    } else if (engine != "pico" && (command == "phones" || formant || psola)) {
        phones = natural_phonemes(text);
    }
    if (command == "phones") {
        args.check_empty();
        print_phones(phones);
        return 0;
    }

    std::vector<std::int16_t> pcm(max_frames);
    RenderResult result;
    if (formant || psola) {
        FormantVoiceConfig voice;
        PhonemeParams phrase;
        if (formant) formant_fields(voice, args.reader());
        phone_fields(phrase, args.reader());
        std::vector<PhonemeParams> params(phones.size(), phrase);
        for (std::size_t i = 0; i < params.size(); ++i) {
            phone_fields(params[i], args.reader("phone." + std::to_string(i) + "."));
            if (!supports_modifier(params[i].modifier, formant, rhythm))
                throw std::runtime_error("Modifier unavailable for this engine or mode.");
        }
        const auto kind = formant ? Vocoder::formant : Vocoder::psola;
        if (rhythm) {
            RhythmConfig config;
            rhythm_fields(config, args.reader("rhythm."));
            args.check_empty();
            SpeechPlan plan;
            const auto profile = duration_profile(formant ? DurationEngine::formant : DurationEngine::psola);
            const auto status = schedule(analyzed, config, profile, sample_rate, pcm.size(), plan);
            if (status != PlanStatus::ok) throw std::runtime_error(plan_error(status));
            result = render_tools(kind, analyzed, plan, phrase, pcm, nullptr, nullptr, nullptr, &voice, params);
        } else {
            args.check_empty();
            result = render_tools(kind, text, phrase.pitch_hz, phrase.speed, pcm, params, nullptr, &voice);
        }
    } else if (engine == "pico") {
        speech::SynthesisConfig config;
        pico_fields(config, args.reader());
        args.check_empty();
        result = render_pico(argv[4], text, config, pcm);
    } else {
        Concatenation settings;
        concat_fields(settings, args.reader());
        args.check_empty();
        if (engine == "phoneme") {
            PhonemeVocoder synth(ArpabetWAVDictionary);
            result = render_units(synth, settings, text, pcm);
        } else {
            AudioDictionary bank(DIPHONES, NUM_DIPHONES, 8000, PhonemeType::ARPAbet, 1, 16);
            DiphoneVocoder synth(bank);
            result = render_units(synth, settings, text, pcm);
        }
    }
    if (!result.ok) throw std::runtime_error("Engine could not render the phrase within the audio or timing limits.");
    const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started);
    const auto header = wav::make_header(sample_rate, result.samples * sizeof(std::int16_t));
    std::cout.write(reinterpret_cast<const char*>(&header), sizeof(header));
    std::cout.write(reinterpret_cast<const char*>(pcm.data()), header.data_bytes);
    std::cerr << std::fixed << std::setprecision(3) << "render_ms=" << elapsed.count() << '\n';
    return std::cout ? 0 : 1;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
