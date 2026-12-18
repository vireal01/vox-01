#include "pot_diagnostics.hpp"

#include <algorithm>
#include <atomic>

#include "board/board.hpp"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "pots";
constexpr auto kSampleTicks = pdMS_TO_TICKS(20);
constexpr auto kReportTicks = pdMS_TO_TICKS(150);
constexpr auto kHeartbeatTicks = pdMS_TO_TICKS(2000);
constexpr int kSaturatedRaw = 4095;  // 12-bit full scale.
static_assert(kSampleTicks > 0);

std::array<std::atomic<int>, 3> g_percentages{};
std::atomic<unsigned> g_movement_count{0};
std::atomic<bool> g_ready{false};

struct Reading {
    int raw;
    int millivolts;
    float normalized;
};

struct Adc {
    adc_oneshot_unit_handle_t unit = nullptr;
    std::array<adc_cali_handle_t, board::kPots.size()> calibration{};

    ~Adc()
    {
        for (auto handle : calibration) {
            if (handle) {
                adc_cali_delete_scheme_curve_fitting(handle);
            }
        }
        if (unit) {
            adc_oneshot_del_unit(unit);
        }
    }

    esp_err_t initialize()
    {
        adc_oneshot_unit_init_cfg_t unit_config{};
        unit_config.unit_id = board::kPotAdcUnit;
        ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_config, &unit), kTag, "Create ADC1");
        adc_oneshot_chan_cfg_t channel_config{};
        channel_config.bitwidth = ADC_BITWIDTH_12;
        for (std::size_t i = 0; i < board::kPots.size(); ++i) {
            const auto& input = board::kPots[i];
            channel_config.atten = input.attenuation;
            adc_unit_t mapped_unit;
            adc_channel_t mapped_channel;
            ESP_RETURN_ON_ERROR(adc_oneshot_io_to_channel(input.gpio, &mapped_unit, &mapped_channel),
                                kTag, "Map GPIO %d", static_cast<int>(input.gpio));
            ESP_RETURN_ON_FALSE(mapped_unit == board::kPotAdcUnit && mapped_channel == input.channel,
                                ESP_ERR_INVALID_ARG, kTag, "Invalid ADC mapping for %s", input.name);
            ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(unit, input.channel, &channel_config),
                                kTag, "Configure %s", input.name);
            adc_cali_curve_fitting_config_t config{};
            config.unit_id = board::kPotAdcUnit;
            config.chan = input.channel;
            config.atten = channel_config.atten;
            config.bitwidth = channel_config.bitwidth;
            ESP_RETURN_ON_ERROR(adc_cali_create_scheme_curve_fitting(&config, &calibration[i]),
                                kTag, "Calibrate %s ADC", input.name);
        }
        return ESP_OK;
    }

    esp_err_t read(std::size_t index, Reading& value)
    {
        std::array<int, 5> samples{};
        for (auto& sample : samples) {
            const auto status = adc_oneshot_read(unit, board::kPots[index].channel, &sample);
            if (status != ESP_OK) {
                return status;
            }
        }
        std::sort(samples.begin(), samples.end());
        value.raw = samples[samples.size() / 2];
        return adc_cali_raw_to_voltage(calibration[index], value.raw, &value.millivolts);
    }
};

void monitor()
{
    Adc adc;
    if (adc.initialize() != ESP_OK) {
        ESP_LOGE(kTag, "Potentiometer diagnostics unavailable");
        return;
    }
    ESP_LOGI(kTag, "Speed, Chaos and Tone ADC ready (factory curve fitting)");
    std::array filters{pot::Filter(board::kPots[0].travel), pot::Filter(board::kPots[1].travel),
                       pot::Filter(board::kPots[2].travel)};
    std::array<Reading, board::kPots.size()> readings{};
    std::array<int, board::kPots.size()> current{};
    auto last = current;
    bool initialized = false;
    std::array<bool, board::kPots.size()> read_failed{};
    auto sample_at = xTaskGetTickCount();
    auto last_report = sample_at;
    auto last_heartbeat = sample_at;
    for (;;) {
        vTaskDelayUntil(&sample_at, kSampleTicks);
        for (std::size_t i = 0; i < readings.size(); ++i) {
            auto& value = readings[i];
            const auto status = adc.read(i, value);
            const bool saturated = status == ESP_OK && value.raw == kSaturatedRaw;
            const bool failed = status != ESP_OK || saturated;
            if (failed && !read_failed[i]) {
                if (saturated) {
                    ESP_LOGW(kTag, "%s ADC saturated: raw=%d mv=%d; holding last position",
                             board::kPots[i].name, value.raw, value.millivolts);
                } else {
                    ESP_LOGW(kTag, "%s ADC read failed: %s", board::kPots[i].name,
                             esp_err_to_name(status));
                }
            }
            read_failed[i] = failed;
            if (!failed) {
                value.normalized = filters[i].update(value.millivolts);
                current[i] = static_cast<int>(value.normalized * 100.0F + 0.5F);
            }
        }
        const auto now = xTaskGetTickCount();
        bool any_moved = false;
        for (std::size_t i = 0; i < current.size(); ++i) {
            any_moved |= pot::moved(current[i], last[i]);
        }
        const bool changed = initialized && now - last_report >= kReportTicks && any_moved;
        if (changed) {
            last_report = now;
        }
        if (!initialized || changed) {
            last = current;
            for (std::size_t i = 0; i < current.size(); ++i) g_percentages[i].store(current[i]);
            if (initialized && any_moved) g_movement_count.fetch_add(1);
        }
        g_ready.store(true);
        if (!initialized || changed || now - last_heartbeat >= kHeartbeatTicks) {
            for (std::size_t i = 0; i < readings.size(); ++i) {
                if (read_failed[i]) {
                    continue;
                }
                const auto& value = readings[i];
                ESP_LOGI(kTag, "%s raw=%d mv=%d normalized=%.3f percent=%d",
                         board::kPots[i].name, value.raw, value.millivolts,
                         static_cast<double>(value.normalized), current[i]);
            }
            last_heartbeat = now;
        }
        initialized = true;
    }
}

void run(void*)
{
    monitor();
    vTaskDelete(nullptr);
}

}  // namespace

pot::Percentages pot::percentages()
{
    Percentages values{};
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = g_percentages[i].load();
    return values;
}

unsigned pot::movement_count() { return g_movement_count.load(); }
bool pot::ready() { return g_ready.load(); }

void pot::start_diagnostics()
{
    if (xTaskCreate(run, "pot_adc", 4096, nullptr, tskIDLE_PRIORITY + 1, nullptr) != pdPASS) {
        ESP_LOGE(kTag, "Could not start ADC task");
    }
}
