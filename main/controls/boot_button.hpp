#pragma once

#include <cstdint>

enum class BootAction { none, next_phrase, render };

class BootButton {
public:
    BootButton(bool pressed, std::uint32_t now, std::uint32_t debounce,
               std::uint32_t hold)
        : raw_(pressed), stable_(pressed), changed_at_(now),
          debounce_(debounce), hold_(hold)
    {}

    BootAction update(bool pressed, std::uint32_t now)
    {
        if (pressed != raw_) {
            raw_ = pressed;
            changed_at_ = now;
        }
        if (raw_ != stable_ && now - changed_at_ >= debounce_) {
            stable_ = raw_;
            if (stable_) {
                pressed_at_ = changed_at_;
                pending_ = true;
            } else if (pending_) {
                pending_ = false;
                return changed_at_ - pressed_at_ >= hold_ ? BootAction::render : BootAction::next_phrase;
            }
        }
        if (pending_ && raw_ && now - pressed_at_ >= hold_) {
            pending_ = false;
            return BootAction::render;
        }
        return BootAction::none;
    }

private:
    bool raw_;
    bool stable_;
    bool pending_ = false;
    std::uint32_t changed_at_;
    std::uint32_t pressed_at_ = 0;
    std::uint32_t debounce_;
    std::uint32_t hold_;
};
