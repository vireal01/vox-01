# VOX-01 implementation plan

## Active milestone — M0 hardware bring-up

**Status** — Implementation present in source. Target build and device
acceptance remain open. M0 covers the ESP32-S3, boot diagnostics, SH1106 text
and debounced BOOT input. Audio, networking and generation are outside M0.

| Acceptance criterion | Evidence and state |
| --- | --- |
| Local Git repository initialized and ESP-IDF v5.5.1 usable for ESP32-S3 | Open. Earlier initialization was denied for `.git`. `git status --short --branch` still reports no repository. `idf.py` is unavailable and restricted network access blocked SDK installation. |
| Build succeeds for ESP32-S3 with the configured flash and PSRAM | Open. Defaults are present in source. `idf.py build` exited 127 with `command not found` in this environment. |
| Firmware flashes and reports chip details, nominal flash and PSRAM sizes, and available heap | Open. Diagnostics are present in source. Serial-port inspection found only Bluetooth ports. No flash or device log was captured. |
| OLED shows readable, correctly aligned wrapped phrases | Host check passed for wrapping, exact line fit, long words, newlines and clipping. The existing temporary C++ smoke-test binary passed on rerun. Panel rendering remains unverified. |
| BOOT advances one phrase per debounced press and cycles through the list | Open on hardware. Button handling and phrase cycling are present in source. |

[README.md](../README.md) contains the commands and device checks used to
collect evidence.

**Next action** — In a shell with network access and permission to write
`.git`, initialize Git and install or activate the SDK using the README.
Run the target build and record its result here. When the board is connected,
flash the image and capture the log, OLED and BOOT observations. Keep M0
active until the open checks pass and the user approves advancing.

## Future milestones

These are proposed scopes. Each needs explicit approval to become active.
Desktop sound and hardware work can run independently when approved. The
absent DAC is only a hardware prerequisite starting with embedded playback.

| Milestone | Scope | Acceptance |
| --- | --- | --- |
| M1 — Desktop sound | Template generator, local TTS, software vocoder, WAV preview | Render and listen to all three directions. Save dry and wet audio and test deterministic fixtures. |
| M2 — Integrated preview | Desktop/device text and state exchange, BOOT-triggered desktop playback | Demonstrate without the DAC that the displayed phrase and heard phrase match. |
| M3 — Embedded playback | PCM5102A, I²S/DMA, WAV upload, PSRAM phrase bank | Play prepared WAV on local trigger. Measure onset latency, retriggers and underruns. |
| M4 — Musical validation | Topic and direction controls, protected external trigger/CV, prepared bank refill | Test real patches, selection changes, repeated triggers and empty banks. Decide whether to proceed based on listening and measurements. |
| M5 — Standalone experiments | Embedded templates, TTS, DSP and optional constrained LLM | Compare quality, speed, memory, power and licenses. Migrate capabilities supported by the results. |
| M6 — Hardware product | Analog stage, rack power, controls, PCB and panel | Verify electrical and mechanical behavior and safe input/output levels. |

### Verification when the scope applies

- Exercise phrase selection, state transitions and buffer limits. Check audio
  conversion and malformed WAV handling. Check deterministic DSP fixtures for
  finite output, duration, sample rate and clipping, and retain dry/wet samples.
- Exercise the preparation pipeline and device round trip, including readiness
  acknowledgement and text/audio ID consistency. On hardware, exercise I²S,
  repeated triggers, concurrent UI and transport activity, and extended runs.
- Measure trigger and analog onset on a common timebase with conditioned
  signals. Report text, TTS, DSP, transfer and readiness timings separately.
  Check signal limits before connecting measurement equipment.
- Compare generators with the same five topics × three directions × five
  phrases, using a fixed voice and vocoder for blind listening. Score adherence
  and diversity, measure time and resource use, and record model, voice, seed
  when available, render settings and sample rate.
