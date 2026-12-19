#pragma once
#include <algorithm>
#include <cstdint>

namespace musical_clock {
enum class Source { internal, external };

// Observe the pulse train even when it is not driving the clock.
class ExternalClock {
public:
    ExternalClock(unsigned ppqn, std::uint64_t inactivity_us)
        : ppqn_(ppqn), inactivity_us_(inactivity_us) {}

    bool pulse(std::uint64_t now_us)
    {
        const bool new_train = trains_ == 0 || now_us - last_pulse_us_ >= inactivity_us_;
        last_pulse_us_ = now_us;
        if (new_train) {
            ++trains_;
            pulses_to_beat_ = ppqn_;
            last_beat_us_ = now_us;
            candidate_bpm_ = 0;
            return true;
        }

        if (--pulses_to_beat_ != 0) return false;
        pulses_to_beat_ = ppqn_;
        const auto period = now_us - last_beat_us_;
        last_beat_us_ = now_us;
        if (period != 0) {
            const auto measured = static_cast<int>(std::clamp<std::uint64_t>(
                (60'000'000 + period / 2) / period, 40, 240));
            // Ignore one-BPM jitter and require two agreeing measurements
            // before revising an established tempo within a pulse train.
            if (candidate_bpm_ == 0 ||
                ((measured < bpm_ - 1 || measured > bpm_ + 1) &&
                 measured >= candidate_bpm_ - 1 && measured <= candidate_bpm_ + 1)) {
                bpm_ = measured;
            }
            candidate_bpm_ = measured;
        }
        return true;
    }

    unsigned trains() const { return trains_; }
    int bpm() const { return bpm_; }

private:
    unsigned ppqn_;
    std::uint64_t inactivity_us_;
    unsigned trains_ = 0;
    unsigned pulses_to_beat_ = 0;
    std::uint64_t last_pulse_us_ = 0;
    std::uint64_t last_beat_us_ = 0;
    int bpm_ = 0;
    int candidate_bpm_ = 0;
};

// Integrate tempo against monotonic microseconds, retaining fractional phase.
class Clock {
public:
    explicit Clock(std::uint64_t now_us) : last_us_(now_us) {}
    std::uint64_t advance(std::uint64_t now_us, unsigned bpm) {
        if (now_us <= last_us_) return 0;
        phase_ += (now_us - last_us_) * bpm;
        last_us_ = now_us;
        const auto count = phase_ / kBeat;
        phase_ %= kBeat;
        return count;
    }
    std::uint64_t last_beat_us(unsigned bpm) const { return last_us_ - phase_ / bpm; }
private:
    static constexpr std::uint64_t kBeat = 60'000'000;
    std::uint64_t last_us_;
    std::uint64_t phase_ = 0;
};
}
