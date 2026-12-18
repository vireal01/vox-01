#pragma once

#include "driver/i2c_master.h"
#include "oled_text.hpp"

class Sh1106 {
public:
    struct Config {
        i2c_port_num_t port;
        gpio_num_t sda;
        gpio_num_t scl;
        std::uint16_t address;
        std::uint16_t alternate_address;
        std::uint32_t clock_hz;
        std::uint8_t column_offset;
        bool rotate_180 = false;
    };

    explicit Sh1106(Config config) : config_(config) {}
    ~Sh1106();
    Sh1106(const Sh1106&) = delete;
    Sh1106& operator=(const Sh1106&) = delete;

    esp_err_t initialize(const oled::Frame& frame);
    esp_err_t show(const oled::Frame& frame) const;
    esp_err_t show_region(const oled::Frame& frame, std::size_t x, std::size_t width,
                          std::size_t first_page, std::size_t page_count) const;

private:
    Config config_;
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t device_ = nullptr;
};
