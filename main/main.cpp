#include <cinttypes>
#include <cstdio>
#include <optional>

#include "audio/dac_playback.hpp"
#include "audio/formant_presets.hpp"
#ifdef VOX_DIPHONE
#include "audio/experiment_diphone.hpp"
#endif
#include "audio/phrase_bank.hpp"
#include "audio/quantized_trigger.hpp"
#include "board/board.hpp"
#include "controls/boot_button.hpp"
#include "controls/panel_controls.hpp"
#include "controls/pot_diagnostics.hpp"
#include "controls/potentiometer.hpp"
#include "controls/menu.hpp"
#include "display/menu_screen.hpp"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "transport/wav_serial.hpp"

namespace {

constexpr char kTag[] = "vox01";
constexpr char kPanelTag[] = "panel";
constexpr auto kPanelSampleUs = 1000;
constexpr UBaseType_t kPanelQueueLength = 32;
constexpr TickType_t kPollTicks = pdMS_TO_TICKS(10);
constexpr TickType_t kDebounceTicks = pdMS_TO_TICKS(30);
constexpr TickType_t kHoldTicks = pdMS_TO_TICKS(1000);
static_assert(kPollTicks > 0 && kDebounceTicks > kPollTicks && kHoldTicks > kDebounceTicks);

void log_boot_diagnostics()
{
    esp_chip_info_t chip{};
    esp_chip_info(&chip);
    ESP_LOGI(kTag, "VOX-01 | ESP32-S3 (model %d), %u cores, revision %u.%u, IDF %s",
             static_cast<int>(chip.model), static_cast<unsigned>(chip.cores),
             static_cast<unsigned>(chip.revision / 100),
             static_cast<unsigned>(chip.revision % 100), esp_get_idf_version());

    std::uint32_t flash_size = 0;
    const esp_err_t flash_status = esp_flash_get_physical_size(nullptr, &flash_size);
    if (flash_status == ESP_OK) {
        ESP_LOGI(kTag, "Detected flash: %" PRIu32 " bytes", flash_size);
    } else {
        ESP_LOGW(kTag, "Could not read flash size: %s", esp_err_to_name(flash_status));
    }

    const std::size_t psram_size = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
    ESP_LOGI(kTag, "Free 8-bit heap: %zu bytes internal, %zu bytes PSRAM",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ESP_LOGI(kTag, "Detected PSRAM: %zu bytes", psram_size);
}

const char* panel_message(panel::Event event)
{
    switch (event) {
    case panel::Event::encoder_left: return "Encoder left";
    case panel::Event::encoder_right: return "Encoder right";
    case panel::Event::encoder_clicked: return "Encoder clicked";
    case panel::Event::encoder_held: return "Encoder held";
    case panel::Event::trigger: return "Trigger pressed";
    case panel::Event::repeat: return "Repeat pressed";
    case panel::Event::voice: return "Voice pressed";
    case panel::Event::voice_released: return "Voice released";
    }
    return "";
}

panel::Sample read_panel()
{
    panel::Sample sample{};
    static_assert(board::kPanelButtons.size() == sample.pressed.size());
    for (std::size_t i = 0; i < board::kPanelButtons.size(); ++i) {
        sample.pressed[i] = gpio_get_level(board::kPanelButtons[i]) == 0;
    }
    sample.encoder_a_high = gpio_get_level(board::kEncoderA) != 0;
    sample.encoder_b_high = gpio_get_level(board::kEncoderB) != 0;
    return sample;
}

std::uint32_t panel_time_ms()
{
    return static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
}

struct PanelSampler {
    panel::Controls controls{read_panel(), panel_time_ms()};
    QueueHandle_t queue = xQueueCreate(kPanelQueueLength, sizeof(panel::Event));
};

void queue_external_trigger(void* context)
{
    const auto event = panel::Event::trigger;
    BaseType_t wake = pdFALSE;
    xQueueSendFromISR(static_cast<QueueHandle_t>(context), &event, &wake);
    if (wake) portYIELD_FROM_ISR();
}

void sample_panel(void* context)
{
    auto& sampler = *static_cast<PanelSampler*>(context);
    sampler.controls.update(read_panel(), panel_time_ms(), [&](panel::Event event) {
        xQueueSend(sampler.queue, &event, 0);
    });
}

bool button_pressed()
{
    return gpio_get_level(board::kBootButton) == 0;
}

struct Playback {
    TaskHandle_t app = xTaskGetCurrentTaskHandle();
    QueueHandle_t requests = xQueueCreate(1, sizeof(const phrase_bank::PreparedPhrase*));
};

void play_phrases(void* context)
{
    const auto& playback = *static_cast<Playback*>(context);
    dac_playback::run(playback.requests, playback.app);
}

}  // namespace

extern "C" void app_main()
{
    log_boot_diagnostics();
    const esp_err_t uart_status = wav_serial::initialize();
    if (uart_status != ESP_OK) {
        ESP_LOGW(kTag, "WAV download disabled: %s", esp_err_to_name(uart_status));
    } else {
        ESP_LOGI(kTag, "WAV UART ready (TX GPIO %d, RX GPIO %d)",
                 static_cast<int>(board::kConsoleTx), static_cast<int>(board::kConsoleRx));
    }

    gpio_config_t button_config{};
    button_config.pin_bit_mask = (1ULL << board::kBootButton) |
                                 (1ULL << board::kEncoderA) | (1ULL << board::kEncoderB);
    for (const auto pin : board::kPanelButtons) {
        button_config.pin_bit_mask |= 1ULL << pin;
    }
    button_config.mode = GPIO_MODE_INPUT;
    button_config.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&button_config));

    const esp_err_t dac_status = dac_playback::initialize();
    if (dac_status != ESP_OK) {
        ESP_LOGW(kTag, "I2S initialization failed: %s", esp_err_to_name(dac_status));
    }
    const esp_err_t bank_status = phrase_bank::start();
    if (bank_status != ESP_OK) {
        ESP_LOGE(kTag, "Phrase bank unavailable: %s", esp_err_to_name(bank_status));
    }

    Playback playback;
    const bool playback_ok = dac_status == ESP_OK && playback.requests &&
        xTaskCreate(play_phrases, "vox_play", 4096, &playback, tskIDLE_PRIORITY + 3, nullptr) == pdPASS;
    if (!playback_ok) {
        if (playback.requests) {
            vQueueDelete(playback.requests);
        }
        ESP_LOGE(kTag, "Playback task unavailable");
    }

    menu::Menu menu;
    auto displayed_menu = menu;
    dac_playback::configure_clock(menu.bpm(), menu.metronome_enabled(), menu.volume());
    unsigned displayed_beat = dac_playback::beat_count();
    std::size_t displayed_ready = phrase_bank::ready_count();
    bool displayed_playing = false;
    bool displayed_character = true;
    bool displayed_speaking = false;
    auto displayed_character_engine = menu.active_engine();
    auto displayed_character_preset = menu.active_tools_preset();
    auto displayed_mouth = voice_experiment::Viseme::closed;
    oled::GazeClock gaze_clock;
    auto displayed_gaze = gaze_clock.update(displayed_beat);
    bool eye_write_failed = false;
    bool mouth_write_failed = false;
    bool full_write_failed = false;
    TickType_t displayed_mouth_update = 0;
    static oled::Frame character_frame_cache{};
    character_frame_cache = oled::character_frame(displayed_character_engine, displayed_character_preset, false);
    oled::apply_character_gaze(character_frame_cache, displayed_character_engine,
                              displayed_character_preset, displayed_gaze);
    Sh1106 display(board::kOled);
    const auto display_status = display.initialize(character_frame_cache);
    if (display_status != ESP_OK) {
        ESP_LOGW(kTag, "OLED initialization failed: %s. Phrase output is available on serial.",
                 esp_err_to_name(display_status));
    }

    PanelSampler sampler;
    ESP_ERROR_CHECK(sampler.queue ? ESP_OK : ESP_ERR_NO_MEM);
    gpio_config_t external_inputs{};
    external_inputs.pin_bit_mask = (1ULL << board::kExternalClock) |
                                   (1ULL << board::kExternalTrigger);
    external_inputs.mode = GPIO_MODE_INPUT;
    external_inputs.intr_type = GPIO_INTR_POSEDGE;
    ESP_ERROR_CHECK(gpio_config(&external_inputs));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(board::kExternalTrigger, queue_external_trigger, sampler.queue));
    const auto clock_input_status = dac_playback::connect_external_clock();
    if (clock_input_status != ESP_OK) {
        ESP_LOGW(kTag, "External clock unavailable: %s", esp_err_to_name(clock_input_status));
    }
    esp_timer_handle_t panel_timer{};
    esp_timer_create_args_t timer_args{};
    timer_args.callback = sample_panel;
    timer_args.arg = &sampler;
    timer_args.name = "panel_inputs";
    timer_args.skip_unhandled_events = true;
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &panel_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(panel_timer, kPanelSampleUs));
    ESP_LOGI(kPanelTag, "MVP1 controls ready");

    pot::start_diagnostics();
    const phrase_bank::PreparedPhrase* latest = nullptr;
    auto selection = phrase_bank::selection();
    std::uint32_t voice_controls_revision = 0;
    bool playing = false;
    playback::QuantizedTrigger pending;
    bool displayed_pending = false;
    auto displayed_rhythm_status = voice_experiment::PlanStatus::ok;
    bool menu_visible = false;
    TickType_t last_menu_input = 0;
    bool pots_overlay = false;
    bool displayed_pots_overlay = false;
    TickType_t pots_overlay_until = 0;
    unsigned seen_pot_movement = pot::movement_count();
    unsigned seen_clock_trains = 0;
    std::optional<std::size_t> formant_preset;
    std::optional<std::size_t> binary_preset;
    auto last_continuous = pot::left_to_right(pot::percentages());
    const auto formant_active = [&] {
        return menu.active_engine() == voice::Engine::tinyttstools &&
               menu.active_tools_preset() == voice::ToolsPreset::formant;
    };
    const auto formant_index = [&] {
        return formant_preset.value_or(voice::kDefaultFormantPreset);
    };
    const auto panel_fx = [&] {
        return formant_active() ? formant_index() == voice::kFormantFxPreset
                                : binary_preset.value_or(0) == 1;
    };
    const auto panel_preset_name = [&]() -> std::string_view {
        if (panel_fx()) return voice::kPanelFxName;
        return formant_active() ? voice::kFormantPresets[formant_index()].name : "ORIGINAL";
    };
    const auto eligible_for_repeat = [&] {
        return latest && latest->matches(selection);
    };
    const auto discard_stale = [&] {
        if (latest && !eligible_for_repeat() && !playing && !wav_serial::download_in_progress()) {
            phrase_bank::release_current();
            latest = nullptr;
        }
    };
    const auto start_playback = [&](bool repeat) {
        if (!playback_ok || playing || wav_serial::download_in_progress()) {
            return;
        }
        const auto* phrase = eligible_for_repeat() ? latest : nullptr;
        if (!repeat) {
            phrase = phrase_bank::take_next();
        }
        if (!phrase) {
            ESP_LOGI(kTag, "%s", repeat ? "No phrase to repeat for this selection" : "No prepared phrase yet");
            return;
        }
        latest = phrase;
        playing = true;
        xQueueSend(playback.requests, &phrase, 0);
    };
    const auto trigger = [&](bool repeat) {
        if (!playback_ok || playing || pending.pending() || wav_serial::download_in_progress()) return;
        if (!menu.sync_beat()) { start_playback(repeat); return; }
        const bool available = repeat ? eligible_for_repeat() : phrase_bank::ready_count() > 0;
        if (pending.request(repeat, dac_playback::beat_count(), available, false)) {
            ESP_LOGI(kTag, "Playback waiting for beat");
        }
    };
    const auto apply_selection = [&] {
        if (!phrase_bank::select(menu.active_topic(), voice::kDefaultPreset, menu.active_engine(),
                                 menu.active_tools_preset(), voice_controls_revision,
                                 menu.rhythm_config(), formant_active() && !panel_fx()
                                     ? formant_index() : voice::kDefaultFormantPreset,
                                 panel_fx())) return false;
        pending.cancel();
        selection = phrase_bank::selection();
        discard_stale();
        const auto name = voice::selected_name(selection.engine, selection.tools_preset);
        const auto preset_name = panel_preset_name();
        ESP_LOGI(kTag, "Selection changed: %.*s, preset %.*s, revision %" PRIu32,
                 static_cast<int>(name.size()), name.data(),
                 static_cast<int>(preset_name.size()), preset_name.data(), selection.revision);
        return true;
    };
    BootButton boot(button_pressed(), xTaskGetTickCount(), kDebounceTicks, kHoldTicks);
    for (;;) {
        vTaskDelay(kPollTicks);
        if (ulTaskNotifyTake(pdTRUE, 0)) {
            playing = false;
        }
        discard_stale();

        const auto previous_rhythm = menu.rhythm_config();
        menu.set_external_bpm(dac_playback::external_clock_bpm());
        if (previous_rhythm != menu.rhythm_config()) apply_selection();

        const auto pot_movement = pot::movement_count();
        const auto controls = pot::left_to_right(pot::percentages());
        const auto previous_preset = formant_active() ? formant_preset : binary_preset;
        if (pot::ready()) {
            formant_preset = voice::formant_preset_at(controls[2], formant_preset);
            binary_preset = voice::panel_preset_at(controls[2], binary_preset, 2);
        }
        const bool pot_moved = pot_movement != seen_pot_movement;
        const bool preset_changed = previous_preset != (formant_active() ? formant_preset : binary_preset);
        if (pot_moved || preset_changed) {
            seen_pot_movement = pot_movement;
            pots_overlay = true;
            pots_overlay_until = xTaskGetTickCount() + pdMS_TO_TICKS(1000);
            const bool continuous_changed = menu.active_engine() != voice::Engine::cmu &&
                (pot::moved(controls[0], last_continuous[0]) || pot::moved(controls[1], last_continuous[1]));
            if (preset_changed || continuous_changed) {
                last_continuous = controls;
                ++voice_controls_revision;
                apply_selection();
            }
        }

        for (UBaseType_t i = 0; i < kPanelQueueLength; ++i) {
            panel::Event event{};
            if (xQueueReceive(sampler.queue, &event, 0) != pdTRUE) {
                break;
            }
            ESP_LOGI(kPanelTag, "%s", panel_message(event));
            if (event == panel::Event::voice && menu.cycle_voice()) {
                ++voice_controls_revision;
                pots_overlay = false;
                apply_selection();
            }
            const bool encoder_press = event == panel::Event::encoder_clicked ||
                                       event == panel::Event::encoder_held;
            const bool encoder_turn = event == panel::Event::encoder_left ||
                                      event == panel::Event::encoder_right;
            if (encoder_press || encoder_turn) {
                menu.expire_external_prompt(panel_time_ms());
                const auto previous_source = menu.clock_source();
                const bool opening_menu = !menu_visible && !menu.external_prompt();
                if (opening_menu) {
                    menu.open_main();
                    menu_visible = true;
                }
                last_menu_input = xTaskGetTickCount();
                pots_overlay = false;
                if (!opening_menu || encoder_turn) {
                    const auto previous_rhythm = menu.rhythm_config();
                    const bool selection_changed = menu.handle(event);
                    if (previous_source != menu.clock_source()) {
                        dac_playback::set_clock_source(menu.clock_source());
                    }
                    if (selection_changed || previous_rhythm != menu.rhythm_config()) apply_selection();
                }
            }
            if (!menu.sync_beat()) pending.cancel();
            dac_playback::configure_clock(menu.bpm(), menu.metronome_enabled(), menu.volume());
            if (event == panel::Event::trigger || event == panel::Event::repeat) {
                trigger(event == panel::Event::repeat);
            }
        }

        if (boot.update(button_pressed(), xTaskGetTickCount()) != BootAction::none) {
            trigger(false);
        }

        const bool exportable = latest && (eligible_for_repeat() || wav_serial::download_in_progress());
        wav_serial::poll(exportable ? latest->audio : PcmAudio{});

        const auto beat = dac_playback::beat_count();
        const auto gaze = gaze_clock.update(beat);
        if (pending.pending() && wav_serial::download_in_progress()) pending.cancel();
        if (pending.missed(beat)) pending.cancel();
        if (pending.ready(beat)) {
            const bool repeat = pending.repeat();
            pending.cancel();
            start_playback(repeat);
        }
        const auto ready = phrase_bank::ready_count();
        const auto rhythm_status = phrase_bank::rhythm_status();
        const auto now_ticks = xTaskGetTickCount();
        if (menu_visible &&
            static_cast<TickType_t>(now_ticks - last_menu_input) >= pdMS_TO_TICKS(10000)) {
            menu_visible = false;
        }
        const bool character_speaking = playing;
        const auto character_engine = playing && latest
            ? latest->selection.engine : menu.active_engine();
        const auto character_preset = playing && latest
            ? latest->selection.tools_preset : menu.active_tools_preset();
        const auto mouth = playing && latest
            ? latest->visemes.at(dac_playback::played_sample_position())
            : voice_experiment::Viseme::closed;
        if (pots_overlay && static_cast<int32_t>(now_ticks - pots_overlay_until) >= 0) pots_overlay = false;
        const auto now_ms = panel_time_ms();
        const auto clock_trains = dac_playback::external_clock_trains();
        if (clock_trains != seen_clock_trains) {
            seen_clock_trains = clock_trains;
            if (!menu.external() && !menu.external_prompt()) menu.open_external_prompt(now_ms);
        }
        menu.expire_external_prompt(now_ms);
        const bool show_pots = pots_overlay && !menu.external_prompt();
        const bool character_visible = !menu_visible && !show_pots && !menu.external_prompt();
        const bool character_redraw = character_visible &&
            (full_write_failed || character_visible != displayed_character || character_speaking != displayed_speaking ||
             character_engine != displayed_character_engine || character_preset != displayed_character_preset);
        const bool menu_redraw = !character_visible &&
            (full_write_failed || show_pots || show_pots != displayed_pots_overlay || menu != displayed_menu || ready != displayed_ready || playing != displayed_playing ||
             beat != displayed_beat || rhythm_status != displayed_rhythm_status || pending.pending() != displayed_pending || character_visible != displayed_character);
        if (display_status == ESP_OK && character_visible && !character_redraw) {
            if (gaze != displayed_gaze || eye_write_failed) {
                const auto rect = oled::eye_rect(character_engine, character_preset);
                if (rect[1] != 0) {
                    oled::apply_character_gaze(character_frame_cache, character_engine, character_preset, gaze);
                    eye_write_failed = display.show_region(character_frame_cache, rect[0], rect[1],
                                                           rect[2], rect[3]) != ESP_OK;
                    if (!eye_write_failed) displayed_gaze = gaze;
                }
            }
            if (character_speaking && (mouth != displayed_mouth || mouth_write_failed) &&
                static_cast<TickType_t>(now_ticks - displayed_mouth_update) >= pdMS_TO_TICKS(50)) {
                oled::apply_character_viseme(character_frame_cache, character_engine, character_preset, mouth);
                const auto rect = oled::mouth_rect(character_engine, character_preset);
                mouth_write_failed = display.show_region(character_frame_cache, rect[0], rect[1],
                                                         rect[2], rect[3]) != ESP_OK;
                if (!mouth_write_failed) {
                    displayed_mouth = mouth;
                    displayed_mouth_update = now_ticks;
                }
            }
        }
        if (display_status == ESP_OK && (character_redraw || menu_redraw)) {
            esp_err_t frame_status;
            if (character_visible) {
                character_frame_cache = oled::character_frame(character_engine, character_preset,
                                                               character_speaking);
                if (character_speaking) oled::apply_character_viseme(character_frame_cache, character_engine,
                                                                      character_preset, mouth);
                oled::apply_character_gaze(character_frame_cache, character_engine, character_preset, gaze);
                frame_status = display.show(character_frame_cache);
            }
            else if (show_pots) {
                std::array<std::string_view, 3> labels{"SPEED", "CHAOS", "TONE"};
                std::array<std::array<char, 16>, 3> value_storage{};
                std::array<std::string_view, 3> values{};
                const auto percentages = pot::percentages();
                if (menu.active_engine() == voice::Engine::pico) {
                    labels = {"PITCH", "RATE", "PRESET"};
                    const auto controls = pot::left_to_right(percentages);
                    const int pitch = 50 + (150 * controls[0] + 50) / 100;
                    const int rate = 20 + (230 * controls[1] + 50) / 100;
                    std::snprintf(value_storage[0].data(), value_storage[0].size(), "%d%%", pitch);
                    std::snprintf(value_storage[1].data(), value_storage[1].size(), "%d%%", rate);
                    for (std::size_t i = 0; i < values.size(); ++i) values[i] = value_storage[i].data();
                }
#ifdef VOX_TTS_TOOLS
#ifdef VOX_DIPHONE
                else if (menu.active_engine() == voice::Engine::tinyttstools &&
                         menu.active_tools_preset() == voice::ToolsPreset::diphone) {
                    const auto pots = pot::left_to_right(percentages);
                    const auto controls = voice_experiment::diphone_panel_controls(pots[0], pots[1], 100);
                    labels = {"RESAMPLE", "SPEED", "PRESET"};
                    if (controls.unit_pitch_hz == 0) {
                        values[0] = "NATIVE";
                    } else {
                        std::snprintf(value_storage[0].data(), value_storage[0].size(), "%.0f", controls.unit_pitch_hz);
                        values[0] = value_storage[0].data();
                    }
                    std::snprintf(value_storage[1].data(), value_storage[1].size(), "%.2fx", controls.speed);
                    values[1] = value_storage[1].data();
                }
#endif
                else if (menu.active_engine() == voice::Engine::tinyttstools) {
                    const auto controls = pot::left_to_right(percentages);
                    labels = {"PITCH", "SPEED", "PRESET"};
                    const int pitch_hz = static_cast<int>(voice::tools_pitch_hz(controls[0]) + 0.5F);
                    const float speed = 0.5F + 0.015F * controls[1];
                    std::snprintf(value_storage[0].data(), value_storage[0].size(), "%d Hz", pitch_hz);
                    if (formant_active()) {
                        labels = {"PITCH", "VOICING", "PRESET"};
                        std::snprintf(value_storage[1].data(), value_storage[1].size(), "%d%%", controls[1]);
                    } else {
                        std::snprintf(value_storage[1].data(), value_storage[1].size(), "%.2fx", speed);
                    }
                    for (std::size_t i = 0; i < values.size(); ++i) values[i] = value_storage[i].data();
                }
#endif
                if (values[0].empty()) {
                    for (std::size_t i = 0; i < values.size(); ++i) {
                        std::snprintf(value_storage[i].data(), value_storage[i].size(), "%d%%", percentages[i]);
                        values[i] = value_storage[i].data();
                    }
                }
                if (menu.active_engine() == voice::Engine::cmu) {
                    labels = {"", "", "PRESET"};
                    values[0] = values[1] = "";
                }
                const auto preset_name = panel_preset_name();
                if (formant_active()) {
                    std::snprintf(value_storage[2].data(), value_storage[2].size(), "%u %.*s",
                                  static_cast<unsigned>(formant_index() + 1),
                                  static_cast<int>(preset_name.size()), preset_name.data());
                    values[2] = value_storage[2].data();
                } else {
                    values[2] = preset_name;
                }
                frame_status = display.show(oled::pots_frame(labels, values));
            }
            else frame_status = display.show(oled::menu_frame(menu, ready, playing, bank_status == ESP_OK, beat, pending.pending(), rhythm_status));
            full_write_failed = frame_status != ESP_OK;
            if (full_write_failed) {
                ESP_LOGW(kTag, "OLED update failed: %s", esp_err_to_name(frame_status));
                continue;
            }
            if (character_visible) {
                eye_write_failed = false;
                mouth_write_failed = false;
                displayed_gaze = gaze;
                displayed_mouth = character_speaking ? mouth : voice_experiment::Viseme::closed;
                displayed_mouth_update = now_ticks;
            }
            displayed_menu = menu;
            displayed_pots_overlay = show_pots;
            displayed_beat = beat;
            displayed_ready = ready;
            displayed_playing = playing;
            displayed_rhythm_status = rhythm_status;
            displayed_pending = pending.pending();
            displayed_character = character_visible;
            displayed_speaking = character_speaking;
            displayed_character_engine = character_engine;
            displayed_character_preset = character_preset;
        }
    }
}
