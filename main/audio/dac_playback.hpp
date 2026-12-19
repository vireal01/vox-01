#pragma once

#include "audio/clock.hpp"
#include "esp_err.h"
#include "pcm_audio.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace dac_playback {

// Start silent I²S clocks at boot so the DAC can lock before the first press.
esp_err_t initialize();

void configure_clock(int bpm, bool enabled, int volume);
// Requires the GPIO ISR service and conditioned input configuration.
esp_err_t connect_external_clock();
void set_clock_source(musical_clock::Source source);
unsigned external_clock_trains();
int external_clock_bpm();
unsigned beat_count();
std::uint32_t played_sample_position();
// Continuously owns I2S and mixes speech and metronome into the same stream.
void run(QueueHandle_t requests, TaskHandle_t app);

// Called by the app task. Plays one borrowed 16 kHz mono PCM buffer through
// the PCM5102A and waits for the audio to leave the DMA ring.
esp_err_t play(PcmAudio audio);

}  // namespace dac_playback
