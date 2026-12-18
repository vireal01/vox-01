#include "sh1106.hpp"

#include <algorithm>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "sh1106";
constexpr int kTimeoutMs = 50;
constexpr std::uint8_t kCommand = 0x00;
constexpr std::uint8_t kData = 0x40;
constexpr std::size_t kControllerWidth = 132;

}  // namespace

Sh1106::~Sh1106()
{
    if (device_) {
        i2c_master_bus_rm_device(device_);
    }
    if (bus_) {
        i2c_del_master_bus(bus_);
    }
}

esp_err_t Sh1106::initialize(const oled::Frame& frame)
{
    if (bus_) {
        return ESP_ERR_INVALID_STATE;
    }
    if (config_.column_offset + oled::kWidth > kControllerWidth) {
        return ESP_ERR_INVALID_ARG;
    }

    i2c_master_bus_config_t bus_config{};
    bus_config.i2c_port = config_.port;
    bus_config.sda_io_num = config_.sda;
    bus_config.scl_io_num = config_.scl;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;
    // The breakout or wiring must supply pull-ups to 3.3 V.
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &bus_), kTag, "Create I2C bus");

    // Allow time for the OLED breakout's power-on reset.
    vTaskDelay(pdMS_TO_TICKS(100));
    std::uint16_t address = config_.address;
    esp_err_t probe_status = i2c_master_probe(bus_, address, kTimeoutMs);
    if (probe_status == ESP_ERR_NOT_FOUND && config_.alternate_address != address) {
        ESP_LOGI(kTag, "No I2C response at 0x%02x; trying 0x%02x",
                 static_cast<unsigned>(address), static_cast<unsigned>(config_.alternate_address));
        address = config_.alternate_address;
        probe_status = i2c_master_probe(bus_, address, kTimeoutMs);
    }
    ESP_RETURN_ON_ERROR(probe_status, kTag, "Probe OLED at 0x%02x (SDA GPIO %d, SCL GPIO %d)",
                        static_cast<unsigned>(address), static_cast<int>(config_.sda),
                        static_cast<int>(config_.scl));
    ESP_LOGI(kTag, "I2C device responded at 0x%02x", static_cast<unsigned>(address));

    i2c_device_config_t device_config{};
    device_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device_config.device_address = address;
    device_config.scl_speed_hz = config_.clock_hz;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus_, &device_config, &device_),
                        kTag, "Register OLED");

    const std::uint8_t segment_remap = config_.rotate_180 ? 0xa0 : 0xa1;
    const std::uint8_t com_scan = config_.rotate_180 ? 0xc0 : 0xc8;
    const std::uint8_t setup[] = {
        kCommand,
        0xae,        // Display off while configuring and writing the first frame.
        0x40,        // Display start line 0.
        0xa8, 0x3f,  // 64-row multiplex.
        0xd3, 0x00,  // Display offset 0.
        segment_remap,
        com_scan,
        0xda, 0x12,  // Alternative COM pin layout.
        0xad, 0x8b,  // Enable SH1106 internal DC/DC converter.
        0x81, 0x80,  // Contrast.
        0xa4,        // Drive pixels from display RAM.
        0xa6,        // Normal (non-inverted) pixels.
    };
    ESP_RETURN_ON_ERROR(i2c_master_transmit(device_, setup, sizeof(setup), kTimeoutMs),
                        kTag, "Configure OLED");
    ESP_RETURN_ON_ERROR(show(frame), kTag, "Write first OLED frame");

    constexpr std::uint8_t display_on[] = {kCommand, 0xaf};
    ESP_RETURN_ON_ERROR(i2c_master_transmit(device_, display_on, sizeof(display_on), kTimeoutMs),
                        kTag, "Turn on OLED");
    ESP_LOGI(kTag, "SH1106 setup and first frame sent (rotation %u degrees)",
             config_.rotate_180 ? 180U : 0U);
    return ESP_OK;
}

esp_err_t Sh1106::show(const oled::Frame& frame) const
{
    std::array<std::uint8_t, oled::kWidth + 1> pixels{};
    pixels[0] = kData;
    for (std::size_t page = 0; page < frame.size(); ++page) {
        const std::uint8_t address[] = {
            kCommand,
            static_cast<std::uint8_t>(0xb0 | page),
            static_cast<std::uint8_t>(config_.column_offset & 0x0f),
            static_cast<std::uint8_t>(0x10 | (config_.column_offset >> 4)),
        };
        ESP_RETURN_ON_ERROR(i2c_master_transmit(device_, address, sizeof(address), kTimeoutMs),
                            kTag, "Set OLED page %u", static_cast<unsigned>(page));
        std::copy(frame[page].begin(), frame[page].end(), pixels.begin() + 1);
        ESP_RETURN_ON_ERROR(i2c_master_transmit(device_, pixels.data(), pixels.size(), kTimeoutMs),
                            kTag, "Write OLED page %u", static_cast<unsigned>(page));
    }
    return ESP_OK;
}

esp_err_t Sh1106::show_region(const oled::Frame& frame, std::size_t x, std::size_t width,
                              std::size_t first_page, std::size_t page_count) const
{
    if (!device_ || width == 0 || x + width > oled::kWidth || first_page + page_count > oled::kPages ||
        x + config_.column_offset + width > kControllerWidth) return ESP_ERR_INVALID_ARG;
    std::array<std::uint8_t, oled::kWidth + 1> pixels{};
    pixels[0] = kData;
    for (std::size_t page = first_page; page < first_page + page_count; ++page) {
        const auto column = x + config_.column_offset;
        const std::uint8_t address[] = {kCommand, static_cast<std::uint8_t>(0xb0 | page),
            static_cast<std::uint8_t>(column & 0x0f), static_cast<std::uint8_t>(0x10 | (column >> 4))};
        ESP_RETURN_ON_ERROR(i2c_master_transmit(device_, address, sizeof(address), kTimeoutMs),
                            kTag, "Set OLED partial page %u", static_cast<unsigned>(page));
        std::copy_n(frame[page].begin() + x, width, pixels.begin() + 1);
        ESP_RETURN_ON_ERROR(i2c_master_transmit(device_, pixels.data(), width + 1, kTimeoutMs),
                            kTag, "Write OLED partial page %u", static_cast<unsigned>(page));
    }
    return ESP_OK;
}
