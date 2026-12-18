#pragma once

#include "boot_button.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace panel {

enum class Event { encoder_left, encoder_right, encoder_clicked, encoder_held, trigger, repeat, voice, voice_released };

inline constexpr std::array kButtonEvents{
    Event::encoder_clicked, Event::trigger, Event::repeat, Event::voice,
};

struct Sample {
    std::array<bool, kButtonEvents.size()> pressed;
    bool encoder_a_high;
    bool encoder_b_high;
};

class Controls {
public:
    Controls(const Sample& initial, std::uint32_t now_ms)
        : encoder_button_(initial.pressed.front(), now_ms, kDebounceMs, kHoldMs),
          encoder_state_(encoder_state(initial))
    {
        for (std::size_t i = 1; i < buttons_.size(); ++i) {
            buttons_[i] = {initial.pressed[i], initial.pressed[i], now_ms};
        }
    }

    template <typename Emit>
    void update(const Sample& sample, std::uint32_t now_ms, Emit emit)
    {
        for (std::size_t i = 1; i < buttons_.size(); ++i) {
            auto& button = buttons_[i];
            if (sample.pressed[i] != button.raw) {
                button.raw = sample.pressed[i];
                button.changed_ms = now_ms;
            }
            if (button.raw != button.stable && now_ms - button.changed_ms >= kDebounceMs) {
                button.stable = button.raw;
                if (button.stable) {
                    emit(kButtonEvents[i]);
                } else if (kButtonEvents[i] == Event::voice) {
                    emit(Event::voice_released);
                }
            }
        }

        switch (encoder_button_.update(sample.pressed.front(), now_ms)) {
        case BootAction::next_phrase: emit(Event::encoder_clicked); break;
        case BootAction::render: emit(Event::encoder_held); break;
        case BootAction::none: break;
        }

        const auto next = encoder_state(sample);
        if (next == encoder_state_) {
            return;
        }
        // A leading B is positive. Bounce on one contact cancels as it reverses.
        constexpr int edges[4][4] = {
            {0, -1,  1,  0},
            {1,  0,  0, -1},
            {-1, 0,  0,  1},
            {0,  1, -1,  0},
        };
        const int edge = edges[encoder_state_][next];
        encoder_state_ = next;
        if (edge == 0) {
            encoder_edges_ = 0;
            return;
        }
        encoder_edges_ += edge;
        if (encoder_edges_ == 4 || encoder_edges_ == -4) {
            emit(encoder_edges_ > 0 ? Event::encoder_right : Event::encoder_left);
            encoder_edges_ = 0;
        }
    }

private:
    static constexpr std::uint32_t kDebounceMs = 25;
    static constexpr std::uint32_t kHoldMs = 1000;

    struct Button {
        bool raw;
        bool stable;
        std::uint32_t changed_ms;
    };

    static unsigned encoder_state(const Sample& sample)
    {
        return (sample.encoder_a_high ? 2U : 0U) | (sample.encoder_b_high ? 1U : 0U);
    }

    std::array<Button, kButtonEvents.size()> buttons_{};
    BootButton encoder_button_;
    unsigned encoder_state_;
    int encoder_edges_ = 0;
};

}  // namespace panel
