#include "wav_serial.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

#include "board/board.hpp"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_check.h"
#include "esp_log.h"
#include "mbedtls/base64.h"
#include "sdkconfig.h"
#include "wav_header.hpp"

namespace {

constexpr char kTag[] = "wav_serial";
constexpr std::size_t kChunkBytes = 192;
static_assert(sizeof(wav::Header) <= kChunkBytes);

std::size_t export_offset = 0;
bool exporting = false;

void start_export(PcmAudio audio)
{
    if (exporting) {
        return;
    }
    ESP_LOGI(kTag, "WAV download requested");
    if (audio.samples.empty()) {
        std::puts("VOXWAV ERROR NO_RECORDING");
        std::fflush(stdout);
        return;
    }
    export_offset = 0;
    exporting = true;
    std::printf("VOXWAV BEGIN %zu\n", sizeof(wav::Header) + audio.samples.size_bytes());
}

void send_next_chunk(PcmAudio audio)
{
    if (!exporting) {
        return;
    }

    // One line per poll keeps the button responsive and gives the idle task
    // CPU time during a full-size transfer.
    std::array<unsigned char, 4 * (kChunkBytes / 3) + 1> encoded{};
    const auto pcm = std::as_bytes(audio.samples);
    const auto header = wav::make_header(audio.sample_rate_hz, pcm.size());
    const auto header_bytes = std::as_bytes(std::span{&header, 1});
    const auto bytes = export_offset == 0
        ? header_bytes
        : pcm.subspan(export_offset - header_bytes.size());
    const auto chunk = bytes.first(std::min(kChunkBytes, bytes.size()));
    std::size_t encoded_length = 0;
    const int result = mbedtls_base64_encode(encoded.data(), encoded.size(), &encoded_length,
                                             reinterpret_cast<const unsigned char*>(chunk.data()),
                                             chunk.size());
    if (result != 0) {
        std::puts("VOXWAV ERROR ENCODE");
        exporting = false;
    } else {
        std::printf("VOXWAV DATA %.*s\n", static_cast<int>(encoded_length),
                    reinterpret_cast<const char*>(encoded.data()));
        export_offset += chunk.size();
        if (export_offset == header_bytes.size() + pcm.size()) {
            std::puts("VOXWAV END");
            exporting = false;
        }
    }
    std::fflush(stdout);
}

}  // namespace

esp_err_t wav_serial::initialize()
{
    uart_config_t config{};
    config.baud_rate = CONFIG_ESP_CONSOLE_UART_BAUDRATE;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_XTAL;

    ESP_RETURN_ON_ERROR(uart_param_config(UART_NUM_0, &config), kTag, "Configure WAV UART");
    ESP_RETURN_ON_ERROR(uart_set_pin(UART_NUM_0, board::kConsoleTx, board::kConsoleRx,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE),
                        kTag, "Route WAV UART");
    ESP_RETURN_ON_ERROR(uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0),
                        kTag, "Install WAV UART driver");
    uart_vfs_dev_use_driver(UART_NUM_0);
    return ESP_OK;
}

bool wav_serial::download_in_progress()
{
    return exporting;
}

void wav_serial::poll(PcmAudio audio)
{
    if (!uart_is_driver_installed(UART_NUM_0)) {
        return;
    }

    constexpr char kCommand[] = "VOX_GET_WAV";
    static std::size_t used = 0;
    static bool invalid = false;
    std::array<std::uint8_t, 32> rx{};
    const int count = uart_read_bytes(UART_NUM_0, rx.data(), rx.size(), 0);
    for (int i = 0; i < count; ++i) {
        const char byte = static_cast<char>(rx[i]);
        if (byte == '\n') {
            if (!invalid && used == sizeof(kCommand) - 1) {
                start_export(audio);
            }
            used = 0;
            invalid = false;
        } else if (byte != '\r' && !invalid) {
            if (used == sizeof(kCommand) - 1 || byte != kCommand[used]) {
                invalid = true;
            } else {
                ++used;
            }
        }
    }
    send_next_chunk(audio);
}
