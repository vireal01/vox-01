#pragma once

#include <algorithm>

#include "panel_controls.hpp"
#include "text/topic.hpp"

namespace menu {

enum class Row { voice, topic, direction };

class TopicMenu {
public:
    bool handle(panel::Event event)
    {
        switch (event) {
        case panel::Event::encoder_left:
        case panel::Event::encoder_right: {
            const int step = event == panel::Event::encoder_right ? 1 : -1;
            if (editing_) {
                candidate_ = static_cast<topics::Topic>(std::clamp(
                    static_cast<int>(candidate_) + step, 0,
                    static_cast<int>(topics::kNames.size()) - 1));
            } else {
                row_ = static_cast<Row>(std::clamp(static_cast<int>(row_) + step,
                    static_cast<int>(Row::voice), static_cast<int>(Row::direction)));
            }
            break;
        }
        case panel::Event::encoder_clicked:
            if (editing_) {
                editing_ = false;
                if (active_ != candidate_) {
                    active_ = candidate_;
                    return true;
                }
            } else if (row_ == Row::topic) {
                candidate_ = active_;
                editing_ = true;
            }
            break;
        case panel::Event::encoder_held:
            editing_ = false;
            break;
        default:
            break;
        }
        return false;
    }

    Row row() const { return row_; }
    bool editing() const { return editing_; }
    topics::Topic active() const { return active_; }
    topics::Topic candidate() const { return candidate_; }

    bool operator==(const TopicMenu&) const = default;

private:
    Row row_ = Row::topic;
    bool editing_ = false;
    topics::Topic active_ = topics::Topic::water;
    topics::Topic candidate_ = topics::Topic::water;
};

}  // namespace menu
