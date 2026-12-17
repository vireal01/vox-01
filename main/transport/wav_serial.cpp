#include "wav_serial.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

#include "sdkconfig.h"
#ifdef CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#else
#include "board/board.hpp"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#endif
#include "esp_check.h"
#include "esp_log.h"
#include "mbedtls/base64.h"
#include "wav_header.hpp"

namespace {

constexpr char kTag[] = "wav_serial";
constexpr std::size_t kChunkBytes = 192;
static_assert(sizeof(wav::Header) <= kChunkBytes);

std::size_t export_offset = 0;
bool exporting = false;
PcmAudio recording;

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
    recording = audio;
    export_offset = 0;
    exporting = true;
    std::printf("VOXWAV BEGIN %zu\n", sizeof(wav::Header) + audio.samples.size_bytes());
}

void send_next_chunk()
{
    if (!exporting) {
        return;
    }

    // One line per poll keeps the button responsive and gives the idle task
    // CPU time during a full-size transfer.
    std::array<unsigned char, 4 * (kChunkBytes / 3) + 1> encoded{};
    const auto pcm = std::as_bytes(recording.samples);
    const auto header = wav::make_header(recording.sample_rate_hz, pcm.size());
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
#ifdef CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    usb_serial_jtag_driver_config_t config{.tx_buffer_size = 2048, .rx_buffer_size = 256};
    ESP_RETURN_ON_ERROR(usb_serial_jtag_driver_install(&config), kTag, "Install WAV USB driver");
    usb_serial_jtag_vfs_use_driver();
#else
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
#endif
    return ESP_OK;
}

bool wav_serial::download_in_progress()
{
    return exporting;
}

void wav_serial::poll(PcmAudio audio, RecordingProvider provide_recording)
{
    std::array<std::uint8_t, 32> rx{};
#ifdef CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    if (!usb_serial_jtag_is_driver_installed()) {
        return;
    }
    const int count = usb_serial_jtag_read_bytes(rx.data(), rx.size(), 0);
#else
    if (!uart_is_driver_installed(UART_NUM_0)) {
        return;
    }
    const int count = uart_read_bytes(UART_NUM_0, rx.data(), rx.size(), 0);
#endif

    constexpr std::string_view kCommand = "VOX_GET_WAV";
    constexpr std::string_view kRequestPrefix = "VOX_GET_WAV ";
    static std::array<char, 32> line{};
    static std::size_t used = 0;
    static bool overflow = false;
    for (int i = 0; i < count; ++i) {
        const char byte = static_cast<char>(rx[i]);
        if (byte == '\n') {
            const std::string_view command(line.data(), used);
            if (!overflow && !exporting) {
                if (command == kCommand) {
                    start_export(audio);
                } else if (provide_recording && command.starts_with(kRequestPrefix)) {
                    const auto selected = provide_recording(command.substr(kRequestPrefix.size()));
                    if (!selected.samples.empty()) {
                        start_export(selected);
                    }
                }
            }
            used = 0;
            overflow = false;
        } else if (byte != '\r' && !overflow) {
            if (used == line.size()) {
                overflow = true;
            } else {
                line[used++] = byte;
            }
        }
    }
    send_next_chunk();
}
