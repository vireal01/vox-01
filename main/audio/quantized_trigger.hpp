#pragma once
#include <cstdint>

namespace playback {
// Owned by the app task; the phrase remains in the FIFO until the beat.
class QuantizedTrigger {
public:
    bool request(bool repeat, std::uint32_t beat, bool available, bool busy) {
        if (pending_ || busy || !available) return false;
        pending_ = true; repeat_ = repeat; beat_ = beat;
        return true;
    }
    bool pending() const { return pending_; }
    bool repeat() const { return repeat_; }
    bool ready(std::uint32_t beat) const { return pending_ && beat - beat_ == 1; }
    bool missed(std::uint32_t beat) const { return pending_ && beat - beat_ > 1; }
    void cancel() { pending_ = false; }
private:
    std::uint32_t beat_ = 0;
    bool pending_ = false;
    bool repeat_ = false;
};
}
