# VOX-01 implementation plan

## M0 hardware bring-up — complete

**Status** — The target build passed. Boot diagnostics, OLED text output and
debounced BOOT phrase cycling were verified on the device.

| Acceptance criterion | Evidence and state |
| --- | --- |
| Local Git repository initialized and ESP-IDF v5.5.1 usable for ESP32-S3 | Git is initialized and `main` was pushed to GitHub. ESP-IDF v5.5.1, the ESP32-S3 toolchain and Python dependencies were activated from a temporary installation. |
| Build succeeds for ESP32-S3 with the configured flash and PSRAM | Verified. `IDF_COMPONENT_MANAGER=0 idf.py -D COMPONENTS=main build` exited 0 with ESP-IDF v5.5.1 and produced the bootloader, partition table and 222,064-byte app. Flash arguments specify 16 MiB and generated configuration enables octal PSRAM with boot initialization. The build used the project's main component and its dependencies. |
| Firmware flashes and reports chip details, nominal flash and PSRAM sizes, and available heap | Verified from the user-supplied device boot log. ESP32-S3 rev 0.2, two cores, 16,777,216 bytes flash and 8,388,608 bytes PSRAM. Free 8-bit heap at boot was 387,208 bytes internal and 8,386,308 bytes PSRAM. |
| OLED shows readable, correctly aligned wrapped phrases | Verified by the user on the 1.30-inch I²C OLED after flashing the updated image and checking the phrase cycle. Host checks passed for wrapping and clipping. The responding I²C address was not reported. |
| BOOT advances one phrase per debounced press and cycles through the list | Verified by the user. The fourth phrase wraps back to the first, and holding BOOT for one second advances exactly once. |

[README.md](../README.md) contains the commands and device checks used to
collect evidence.

## Active iteration — English TTS on ESP32-S3

**Question** — Can the ESP32-S3 turn the phrase shown on the OLED into an
intelligible WAV that we can retrieve and open on the Mac?

1. Keep the four existing English phrases. A short BOOT press advances
   the selection on release. Holding BOOT for about one second starts one
   render of the currently displayed phrase. Releasing after a hold keeps
   the selection in place.
2. Synthesize the phrase offline with one default English voice, using
   [PicoTTS for ESP-IDF](https://github.com/DiUS/esp-picotts) as the first
   candidate. Keep the latest completed WAV in RAM using the engine's
   native sample rate. Report when the render is ready or fails.
3. Use a small Mac utility to request the completed WAV over USB serial
   and save it locally. Open it in an audio player and listen for the full
   displayed phrase. The serial transfer carries the WAV bytes separately
   from text logs.

**Acceptance** — Select a phrase with a short BOOT press, start one render
with a long press, and retrieve a WAV that opens on the Mac and contains
that complete phrase. Voice settings, effects, performance benchmarking
and playback on the board are deferred.

**Status** — Implementation present. The C++ host test passed short presses,
holds, debounce and timer wraparound. Five Python tests passed for WAV reception
and malformed or missing responses. The ESP32-S3 build passed with ESP-IDF
v5.5.1 and the pinned PicoTTS checkout supplied through
`IDF_COMPONENT_MANAGER=0 idf.py -D COMPONENTS=main -D EXTRA_COMPONENT_DIRS=<picotts-checkout> build`.
The app is approximately 1.77 MiB in a 3 MiB factory partition.

**On-device result** — The user reported `WAV READY` after holding BOOT.
The original downloader timed out. The follow-up explicitly configures the
UART console and adds first-response and transfer-stall diagnostics, plus a
mode that waits for rendering with the port held open.

**Next action** — Flash the updated image and try downloading after
`WAV READY` or use `fetch_wav.py --wait`. Confirm that the WAV opens and
contains the selected phrase. Listening remains open.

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
