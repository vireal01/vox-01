#pragma once

#include <algorithm>

#include "audio/voice_presets.hpp"
#include "panel_controls.hpp"
#include "text/topic.hpp"

namespace menu {

enum class Row { voice, topic, direction };
enum class Screen { main, voice, preset, topic };

class Menu {
public:
    bool handle(panel::Event event)
    {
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
            screen_ = screen_ == Screen::preset ? Screen::voice : Screen::main;
            break;
        default:
            break;
        }
        return false;
    }

    Row row() const { return row_; }
    Screen screen() const { return screen_; }
    topics::Topic active_topic() const { return active_topic_; }
    topics::Topic candidate_topic() const { return candidate_topic_; }
    voice::PresetId active_preset() const { return active_preset_; }
    voice::PresetId candidate_preset() const { return candidate_preset_; }

    bool operator==(const Menu&) const = default;

private:
    void rotate(int step)
    {
        switch (screen_) {
        case Screen::main:
            row_ = static_cast<Row>(std::clamp(static_cast<int>(row_) + step,
                static_cast<int>(Row::voice), static_cast<int>(Row::direction)));
            break;
        case Screen::topic:
            candidate_topic_ = static_cast<topics::Topic>(std::clamp(
                static_cast<int>(candidate_topic_) + step, 0,
                static_cast<int>(topics::kNames.size()) - 1));
            break;
        case Screen::preset: {
            const auto count = static_cast<int>(voice::kPresets.size());
            candidate_preset_ = static_cast<voice::PresetId>(
                (static_cast<int>(candidate_preset_) + step + count) % count);
            break;
        }
        case Screen::voice:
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
            } else if (row_ == Row::voice) {
                screen_ = Screen::voice;
            }
            return false;
        case Screen::voice:
            candidate_preset_ = active_preset_;
            screen_ = Screen::preset;
            return false;
        case Screen::preset: {
            screen_ = Screen::voice;
            const bool changed = active_preset_ != candidate_preset_;
            active_preset_ = candidate_preset_;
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

    Row row_ = Row::topic;
    Screen screen_ = Screen::main;
    topics::Topic active_topic_ = topics::Topic::water;
    topics::Topic candidate_topic_ = topics::Topic::water;
    voice::PresetId active_preset_ = voice::kDefaultPreset;
    voice::PresetId candidate_preset_ = voice::kDefaultPreset;
};

}  // namespace menu
