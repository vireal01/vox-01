#pragma once

#include <algorithm>
#include <array>
#include <optional>

#include "audio/clock.hpp"
#include "audio/rhythm_scheduler.hpp"

#include "audio/voice_presets.hpp"
#include "panel_controls.hpp"
#include "text/topic.hpp"

namespace menu {

enum class Row { voice, topic, direction, clock };
enum class Screen { main, voice, preset, model, topic, clock, bpm, source, sync, length, grid, pattern, metronome, volume };
enum class VoiceRow { engine, preset, model = engine };
enum class ClockRow { source, bpm, sync, length, grid, pattern, metronome };
enum class Sync { free, beat, rhythm };
inline constexpr std::array kRhythmPatterns{
    voice_experiment::RhythmPattern::whole, voice_experiment::RhythmPattern::words,
    voice_experiment::RhythmPattern::syllables, voice_experiment::RhythmPattern::sparse,
};
enum class MetronomeRow { enabled, volume };
inline constexpr std::uint32_t kExternalPromptMs = 15'000;

class Menu {
public:
    bool handle(panel::Event event)
    {
        if (external_prompt_) {
            if (event == panel::Event::encoder_left) external_yes_ = true;
            if (event == panel::Event::encoder_right) external_yes_ = false;
            if (event == panel::Event::encoder_clicked) {
                if (external_yes_) {
                    source_ = musical_clock::Source::external;
                    candidate_source_ = source_;
                }
                external_prompt_ = false;
            }
            return false;
        }
        switch (event) {
        case panel::Event::encoder_left:
            rotate(-1);
            break;
        case panel::Event::encoder_right:
            rotate(1);
            break;
        case panel::Event::encoder_clicked:
            return click();
        case panel::Event::encoder_held:
            switch (screen_) {
            case Screen::preset: case Screen::model: screen_ = Screen::voice; break;
            case Screen::bpm: case Screen::source: case Screen::sync:
            case Screen::length: case Screen::grid: case Screen::pattern:
            case Screen::metronome: screen_ = Screen::clock; break;
            case Screen::volume: screen_ = Screen::metronome; break;
            default: screen_ = Screen::main; break;
            }
            break;
        default:
            break;
        }
        return false;
    }

    void open_main() { screen_ = Screen::main; }

    void open_external_prompt(std::uint32_t now_ms)
    {
        external_prompt_ = true;
        external_yes_ = true;
        external_prompt_started_ms_ = now_ms;
    }

    void expire_external_prompt(std::uint32_t now_ms)
    {
        if (external_prompt_ && now_ms - external_prompt_started_ms_ >= kExternalPromptMs) {
            external_prompt_ = false;
        }
    }

    bool external_prompt() const { return external_prompt_; }
    bool external_yes() const { return external_yes_; }
    musical_clock::Source clock_source() const { return source_; }
    musical_clock::Source candidate_source() const { return candidate_source_; }
    void set_external_bpm(int bpm) { external_bpm_ = bpm; }

    Row row() const { return row_; }
    Screen screen() const { return screen_; }
    topics::Topic active_topic() const { return active_topic_; }
    topics::Topic candidate_topic() const { return candidate_topic_; }
    voice::Engine active_engine() const { return active_engine_; }
    bool cycle_voice()
    {
#ifdef VOX_TTS_TOOLS
        if (active_engine_ == voice::Engine::pico) {
            active_engine_ = voice::Engine::tinyttstools;
            active_tools_preset_ = voice::ToolsPreset::formant;
        } else if (active_engine_ == voice::Engine::tinyttstools &&
                   active_tools_preset_ == voice::ToolsPreset::formant) {
            active_tools_preset_ = voice::ToolsPreset::psola;
#ifdef VOX_DIPHONE
        } else if (active_engine_ == voice::Engine::tinyttstools &&
                   active_tools_preset_ == voice::ToolsPreset::psola) {
            active_tools_preset_ = voice::ToolsPreset::diphone;
#endif
        } else {
            active_engine_ = voice::Engine::pico;
            active_tools_preset_ = voice::ToolsPreset::psola;
        }
        return true;
#else
        return false;
#endif
    }
    voice::Engine candidate_engine() const { return candidate_engine_; }
    VoiceRow voice_row() const { return voice_row_; }
    voice::PresetId active_preset() const { return active_preset_; }
    voice::PresetId candidate_preset() const { return candidate_preset_; }
    voice::ToolsPreset active_tools_preset() const { return active_tools_preset_; }
    voice::ToolsPreset candidate_tools_preset() const { return candidate_tools_preset_; }

    ClockRow clock_row() const { return clock_row_; }
    MetronomeRow metronome_row() const { return metronome_row_; }
    int bpm() const { return bpm_; }
    bool external() const { return source_ == musical_clock::Source::external; }
    int active_bpm() const { return external() && external_bpm_ ? external_bpm_ : bpm_; }
    Sync sync() const { return sync_; }
    bool sync_beat() const { return sync_ != Sync::free; }
    int rhythm_beats() const { return 1 << length_index_; }
    int rhythm_grid() const { return 4 << grid_index_; }
    int rhythm_pattern_index() const { return pattern_index_; }
    std::optional<voice_experiment::RhythmConfig> rhythm_config() const
    {
        if (sync_ != Sync::rhythm) return std::nullopt;
        return voice_experiment::RhythmConfig{
            static_cast<std::uint16_t>(active_bpm()), static_cast<std::uint8_t>(rhythm_beats()),
            static_cast<std::uint8_t>(4 >> grid_index_), kRhythmPatterns[pattern_index_], 0,
        };
    }
    bool metronome_enabled() const { return metronome_enabled_; }
    int volume() const { return volume_; }
    bool operator==(const Menu&) const = default;

private:
    void rotate(int step)
    {
        switch (screen_) {
        case Screen::main:
            row_ = static_cast<Row>(std::clamp(static_cast<int>(row_) + step,
                static_cast<int>(Row::voice), static_cast<int>(Row::clock)));
            break;
        case Screen::topic:
            candidate_topic_ = static_cast<topics::Topic>(std::clamp(
                static_cast<int>(candidate_topic_) + step, 0,
                static_cast<int>(topics::kNames.size()) - 1));
            break;
        case Screen::preset: {
            if (active_engine_ == voice::Engine::tinyttstools) {
                const int count = static_cast<int>(voice::kToolsPresets.size());
                candidate_tools_preset_ = voice::kToolsPresets[(static_cast<int>(voice::tools_index(candidate_tools_preset_)) + step + count) % count];
                break;
            }
            const auto count = static_cast<int>(voice::kPresets.size());
            candidate_preset_ = static_cast<voice::PresetId>(
                (static_cast<int>(candidate_preset_) + step + count) % count);
            break;
        }
        case Screen::clock:
            clock_row_ = static_cast<ClockRow>(std::clamp(static_cast<int>(clock_row_) + step, 0, static_cast<int>(ClockRow::metronome)));
            break;
        case Screen::bpm: bpm_ = std::clamp(bpm_ + step, 40, 240); break;
        case Screen::source:
            candidate_source_ = step < 0 ? musical_clock::Source::internal : musical_clock::Source::external;
            break;
        case Screen::sync:
            sync_ = static_cast<Sync>((static_cast<int>(sync_) + step + 3) % 3);
            break;
        case Screen::length: length_index_ = std::clamp(length_index_ + step, 0, 3); break;
        case Screen::grid: grid_index_ = std::clamp(grid_index_ + step, 0, 2); break;
        case Screen::pattern: pattern_index_ = std::clamp(pattern_index_ + step, 0, 3); break;
        case Screen::metronome:
            metronome_row_ = static_cast<MetronomeRow>(std::clamp(static_cast<int>(metronome_row_) + step, 0, 1));
            break;
        case Screen::volume: volume_ = std::clamp(volume_ + step * 5, 0, 100); break;
        case Screen::model: {
            std::size_t index = 0;
            while (index < voice::engine_count() && voice::engine_at(index) != candidate_engine_) ++index;
            const auto count = voice::engine_count();
            candidate_engine_ = voice::engine_at((static_cast<int>(index) + step + static_cast<int>(count)) % count);
            break;
        }
        case Screen::voice:
            if (voice::engine_count() > 1)
                voice_row_ = static_cast<VoiceRow>(std::clamp(static_cast<int>(voice_row_) + step, 0, 1));
            break;
        }
    }

    bool click()
    {
        switch (screen_) {
        case Screen::main:
            if (row_ == Row::topic) {
                candidate_topic_ = active_topic_;
                screen_ = Screen::topic;
            } else if (row_ == Row::clock) {
                screen_ = Screen::clock;
            }
            return false;
        case Screen::clock:
            if (clock_row_ == ClockRow::source) {
                candidate_source_ = source_;
                screen_ = Screen::source;
            } else if (clock_row_ == ClockRow::bpm) screen_ = Screen::bpm;
            else if (clock_row_ == ClockRow::sync) screen_ = Screen::sync;
            else if (clock_row_ == ClockRow::length) screen_ = Screen::length;
            else if (clock_row_ == ClockRow::grid) screen_ = Screen::grid;
            else if (clock_row_ == ClockRow::pattern) screen_ = Screen::pattern;
            else if (clock_row_ == ClockRow::metronome) screen_ = Screen::metronome;
            return false;
        case Screen::source:
            source_ = candidate_source_;
            screen_ = Screen::clock;
            return false;
        case Screen::bpm: case Screen::sync:
        case Screen::length: case Screen::grid: case Screen::pattern:
            screen_ = Screen::clock;
            return false;
        case Screen::metronome:
            if (metronome_row_ == MetronomeRow::enabled) metronome_enabled_ = !metronome_enabled_;
            else screen_ = Screen::volume;
            return false;
        case Screen::volume: screen_ = Screen::metronome; return false;
        case Screen::voice: return false;
        case Screen::model: {
            screen_ = Screen::voice;
            const bool changed = active_engine_ != candidate_engine_;
            active_engine_ = candidate_engine_;
            return changed;
        }
        case Screen::preset: {
            screen_ = Screen::voice;
            bool changed = false;
            if (active_engine_ == voice::Engine::tinyttstools) {
                changed = active_tools_preset_ != candidate_tools_preset_;
                active_tools_preset_ = candidate_tools_preset_;
            } else {
                changed = active_preset_ != candidate_preset_;
                active_preset_ = candidate_preset_;
            }
            return changed;
        }
        case Screen::topic: {
            screen_ = Screen::main;
            const bool changed = active_topic_ != candidate_topic_;
            active_topic_ = candidate_topic_;
            return changed;
        }
        }
        return false;
    }

    ClockRow clock_row_ = ClockRow::bpm;
    MetronomeRow metronome_row_ = MetronomeRow::enabled;
    int bpm_ = 120;
    int volume_ = 50;
    musical_clock::Source source_ = musical_clock::Source::internal;
    musical_clock::Source candidate_source_ = musical_clock::Source::internal;
    int external_bpm_ = 0;
    bool external_prompt_ = false;
    bool external_yes_ = true;
    std::uint32_t external_prompt_started_ms_ = 0;
    Sync sync_ = Sync::free;
    int length_index_ = 2;
    int grid_index_ = 1;
    int pattern_index_ = 2;
    bool metronome_enabled_ = false;
    Row row_ = Row::topic;
    Screen screen_ = Screen::main;
    topics::Topic active_topic_ = topics::Topic::cyberpunk;
    topics::Topic candidate_topic_ = topics::Topic::cyberpunk;
    VoiceRow voice_row_ = VoiceRow::preset;
    voice::Engine active_engine_ = voice::Engine::pico;
    voice::Engine candidate_engine_ = voice::Engine::pico;
    voice::PresetId active_preset_ = voice::kDefaultPreset;
    voice::PresetId candidate_preset_ = voice::kDefaultPreset;
    voice::ToolsPreset active_tools_preset_ = voice::ToolsPreset::psola;
    voice::ToolsPreset candidate_tools_preset_ = voice::ToolsPreset::psola;
};

}  // namespace menu
