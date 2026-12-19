#include "dac_playback.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include "audio/clock.hpp"
#include "audio/phrase_bank.hpp"

#include "board/board.hpp"
#include "driver/i2s_std.h"
#include "esp_timer.h"

namespace {

constexpr std::uint32_t kSampleRateHz = 16'000;
constexpr std::size_t kFramesPerBlock = 128;
constexpr std::size_t kDmaBlocks = 4;
constexpr std::uint32_t kWriteTimeoutMs = 250;

// The app initializes the channel before the playback task uses this staging buffer.
i2s_chan_handle_t output = nullptr;
std::array<std::int32_t, 2 * kFramesPerBlock> stereo{};
std::atomic<int> clock_bpm{120};
std::atomic<int> click_volume{50};
std::atomic<bool> click_enabled{false};
std::atomic<unsigned> beats{0};
std::atomic<std::uint32_t> playback_position{0};
QueueHandle_t beat_events = nullptr;
esp_timer_handle_t clock_timer = nullptr;
musical_clock::Clock* clock_state = nullptr;
QueueHandle_t clock_edges = nullptr;
constexpr UBaseType_t kClockQueueLength = 32;
musical_clock::ExternalClock external_clock(board::kExternalClockPpqn,
                                            board::kExternalClockInactivityUs);
std::atomic<unsigned> external_trains{0};
std::atomic<int> external_bpm{0};

struct ClockSelection {
    musical_clock::Source source = musical_clock::Source::internal;
    std::uint64_t since_us = 0;
};
ClockSelection clock_selection;
portMUX_TYPE clock_selection_lock = portMUX_INITIALIZER_UNLOCKED;

void queue_clock_edge(void* context)
{
    const auto timestamp = static_cast<std::uint64_t>(esp_timer_get_time());
    BaseType_t wake = pdFALSE;
    xQueueSendFromISR(static_cast<QueueHandle_t>(context), &timestamp, &wake);
    if (wake) portYIELD_FROM_ISR();
}

void publish_beats(unsigned count, std::uint64_t latest)
{
    beats.fetch_add(count);
    xQueueOverwrite(beat_events, &latest);
}

void tick_clock(void*)
{
    const auto now = static_cast<std::uint64_t>(esp_timer_get_time());
    const auto bpm = static_cast<unsigned>(clock_bpm.load());
    const auto count = clock_state->advance(now, bpm);
    portENTER_CRITICAL(&clock_selection_lock);
    const auto selection = clock_selection;
    portEXIT_CRITICAL(&clock_selection_lock);
    const bool internal = selection.source == musical_clock::Source::internal;
    if (internal && count && clock_state->last_beat_us(bpm) >= selection.since_us) {
        publish_beats(static_cast<unsigned>(count), clock_state->last_beat_us(bpm));
    }
    for (UBaseType_t i = 0; i < kClockQueueLength; ++i) {
        std::uint64_t edge;
        if (xQueueReceive(clock_edges, &edge, 0) != pdTRUE) break;
        const bool beat = external_clock.pulse(edge);
        external_trains.store(external_clock.trains());
        external_bpm.store(external_clock.bpm());
        if (!internal && beat && edge >= selection.since_us) publish_beats(1, edge);
    }
}

esp_err_t start_clock()
{
    if (clock_timer) return ESP_OK;
    beat_events = xQueueCreate(1, sizeof(std::uint64_t));
    if (!beat_events) return ESP_ERR_NO_MEM;
    clock_edges = xQueueCreate(kClockQueueLength, sizeof(std::uint64_t));
    if (!clock_edges) {
        vQueueDelete(beat_events);
        beat_events = nullptr;
        return ESP_ERR_NO_MEM;
    }
    static musical_clock::Clock clock(static_cast<std::uint64_t>(esp_timer_get_time()));
    clock_state = &clock;
    esp_timer_create_args_t args{};
    args.callback = tick_clock;
    args.name = "musical_clock";
    args.skip_unhandled_events = true;
    esp_err_t err = esp_timer_create(&args, &clock_timer);
    if (err == ESP_OK) err = esp_timer_start_periodic(clock_timer, 1000);
    if (err != ESP_OK) {
        if (clock_timer) esp_timer_delete(clock_timer);
        clock_timer = nullptr;
        vQueueDelete(clock_edges);
        clock_edges = nullptr;
        vQueueDelete(beat_events);
        beat_events = nullptr;
    }
    return err;
}

esp_err_t start_output()
{
    i2s_chan_handle_t tx = nullptr;
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = kDmaBlocks;
    channel.dma_frame_num = kFramesPerBlock;
    channel.auto_clear_after_cb = true;
    esp_err_t err = i2s_new_channel(&channel, &tx, nullptr);
    if (err != ESP_OK) {
        return err;
    }

    // The PCM5102A's BCK PLL at 16 kHz requires 64 BCK ticks per stereo frame.
    const i2s_std_config_t config{
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRateHz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = board::kDacBclk,
            .ws = board::kDacLrclk,
            .dout = board::kDacData,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {},
        },
    };
    err = i2s_channel_init_std_mode(tx, &config);
    if (err == ESP_OK) {
        err = i2s_channel_enable(tx);
    }
    if (err != ESP_OK) {
        i2s_del_channel(tx);
        return err;
    }
    output = tx;
    return ESP_OK;
}

esp_err_t write_block()
{
    std::size_t written = 0;
    const auto bytes = std::as_bytes(std::span{stereo});
    const esp_err_t err = i2s_channel_write(output, bytes.data(), bytes.size(), &written,
                                            kWriteTimeoutMs);
    if (err != ESP_OK) {
        return err;
    }
    return written == bytes.size() ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

}  // namespace

esp_err_t dac_playback::initialize()
{
    const auto err = start_clock();
    if (err != ESP_OK) return err;
    return output ? ESP_OK : start_output();
}

esp_err_t dac_playback::play(PcmAudio audio)
{
    if (audio.sample_rate_hz != kSampleRateHz || audio.samples.empty()) {
        return ESP_ERR_INVALID_ARG;
    }
    const esp_err_t initialized = initialize();
    if (initialized != ESP_OK) {
        return initialized;
    }

    auto remaining = audio.samples;
    while (!remaining.empty()) {
        const std::size_t frames = std::min(remaining.size(), kFramesPerBlock);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            // Preserve the signed PCM16 value in the high 16 bits of each slot.
            const std::int32_t sample = remaining[frame] * std::int32_t{65'536};
            stereo[2 * frame] = sample;
            stereo[2 * frame + 1] = sample;
        }
        std::fill(stereo.begin() + 2 * frames, stereo.end(), 0);
        const esp_err_t err = write_block();
        if (err != ESP_OK) {
            return err;
        }
        remaining = remaining.subspan(frames);
    }

    // Allow the last audio block to finish instead of reporting only that it
    // was queued. The enabled channel keeps the PLL locked with silent frames.
    stereo.fill(0);
    for (std::size_t block = 0; block < kDmaBlocks; ++block) {
        const esp_err_t err = write_block();
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}

void dac_playback::configure_clock(int bpm, bool enabled, int volume)
{
    clock_bpm.store(bpm); click_volume.store(volume); click_enabled.store(enabled);
}

esp_err_t dac_playback::connect_external_clock()
{
    if (!clock_edges) return ESP_ERR_INVALID_STATE;
    return gpio_isr_handler_add(board::kExternalClock, queue_clock_edge, clock_edges);
}

void dac_playback::set_clock_source(musical_clock::Source source)
{
    portENTER_CRITICAL(&clock_selection_lock);
    clock_selection = {source, static_cast<std::uint64_t>(esp_timer_get_time())};
    portEXIT_CRITICAL(&clock_selection_lock);
}

unsigned dac_playback::external_clock_trains() { return external_trains.load(); }
int dac_playback::external_clock_bpm() { return external_bpm.load(); }

unsigned dac_playback::beat_count() { return beats.load(); }
std::uint32_t dac_playback::played_sample_position() { return playback_position.load(std::memory_order_acquire); }

void dac_playback::run(QueueHandle_t requests, TaskHandle_t app)
{
    const phrase_bank::PreparedPhrase* phrase = nullptr;
    std::size_t position = 0;
    int drain = 0;
    int click_left = 0;
    for (;;) {
        if (!phrase && drain == 0) {
            if (xQueueReceive(requests, &phrase, 0) == pdTRUE) {
                position = 0;
                playback_position.store(0, std::memory_order_release);
            }
        }
        const bool enabled = click_enabled.load();
        const int volume = click_volume.load();
        std::uint64_t event_us = 0;
        if (xQueueReceive(beat_events, &event_us, 0) == pdTRUE && enabled &&
            static_cast<std::uint64_t>(esp_timer_get_time()) - event_us < 100'000) {
            click_left = 320;
        }
        for (std::size_t i = 0; i < kFramesPerBlock; ++i) {
            int sample = 0;
            if (phrase && position < phrase->audio.samples.size()) sample = phrase->audio.samples[position++];
            if (enabled && click_left > 0) {
                const int envelope = click_left * 9000 * volume / (320 * 100);
                sample += ((click_left / 8) % 2 ? envelope : -envelope);
                --click_left;
            } else if (!enabled) click_left = 0;
            sample = std::clamp(sample, -32768, 32767);
            stereo[2 * i] = stereo[2 * i + 1] = sample * std::int32_t{65536};
        }
        if (write_block() != ESP_OK) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
        if (phrase) playback_position.store(static_cast<std::uint32_t>(position > kFramesPerBlock * kDmaBlocks ? position - kFramesPerBlock * kDmaBlocks : 0), std::memory_order_release);
        if (phrase && position == phrase->audio.samples.size()) { phrase = nullptr; drain = kDmaBlocks; }
        else if (drain > 0) {
            playback_position.fetch_add(kFramesPerBlock, std::memory_order_release);
            if (--drain == 0) xTaskNotifyGive(app);
        }
    }
}
