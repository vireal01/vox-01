#include "dac_playback.hpp"

#include <algorithm>
#include <array>

#include "board/board.hpp"
#include "driver/i2s_std.h"

namespace {

constexpr std::uint32_t kSampleRateHz = 16'000;
constexpr std::size_t kFramesPerBlock = 128;
constexpr std::size_t kDmaBlocks = 4;
constexpr std::uint32_t kWriteTimeoutMs = 250;

// The app initializes the channel before the playback task uses this staging buffer.
i2s_chan_handle_t output = nullptr;
std::array<std::int32_t, 2 * kFramesPerBlock> stereo{};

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
