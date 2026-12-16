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

## English TTS on ESP32-S3 — render and download verified

**Question** — Can the ESP32-S3 turn the phrase shown on the OLED into an
intelligible WAV that we can retrieve and open on the Mac?

1. Keep the four existing English phrases. A short BOOT press advances
   the selection on release. Holding BOOT for about one second starts one
   render of the currently displayed phrase. Releasing after a hold keeps
   the selection in place.
2. Synthesize the phrase offline with one default English voice, using
   [PicoTTS for ESP-IDF](https://github.com/DiUS/esp-picotts) as the first
   candidate. Keep the latest completed PCM using the engine's
   native sample rate in PSRAM and add a WAV header during export. Report
   when the render is ready or fails.
3. Use a small Mac utility to request the completed WAV over USB serial
   and save it locally. Open it in an audio player and listen for the full
   displayed phrase. The serial transfer carries the WAV bytes separately
   from text logs.

**Acceptance** — Select a phrase with a short BOOT press, start one render
with a long press, and retrieve a WAV that opens on the Mac and contains
that complete phrase. Voice settings, effects, performance benchmarking
and playback on the board are deferred.

**Host checks** — The C++20 BOOT test passed short presses, holds, debounce
and timer wraparound. `python -m unittest discover -s tests -v` passed all
seven WAV receiver tests.

**Target build** — The build passed with ESP-IDF v5.5.1 and the pinned
PicoTTS checkout. The command was
`IDF_COMPONENT_MANAGER=0 idf.py -D COMPONENTS=main -D EXTRA_COMPONENT_DIRS="$PICO_CHECKOUT" build`,
where `PICO_CHECKOUT` is the path to the pinned checkout.

**On-device result** — The user confirmed the render after holding BOOT
and the OLED display. The Mac saved `vox-test.wav` over USB serial. The WAV
parser verified 131,072 PCM bytes, mono PCM16, 16 kHz and 4.096 seconds of
audio. Listening to confirm the full spoken phrase matches the OLED text
remains open.

**PCM refactor** — The text stub, PicoTTS synthesis and WAV serial export
have separate module APIs within the existing ESP-IDF component.

- Host — The BOOT and WAV header tests compiled with
  `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/$test.cpp -o build/host/$test`
  and passed when run as `build/host/$test` for `boot_button_test` and
  `wav_header_test`. `python -m unittest discover -s tests -v` passed eight tests.
- Target — The clean ESP-IDF v5.5.1 build passed with
  `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -D COMPONENTS=main -D EXTRA_COMPONENT_DIRS="$PICO_CHECKOUT" build`.
- Device — The refactored image awaits a repeat of the OLED, BOOT and
  download checks. The observations above are from the preceding image.

**Next action** — Verify the refactored image on the board and listen to
the downloaded WAV on the Mac to confirm that it matches the OLED phrase.
For the next iteration, consider a small on-device English template
generator that feeds the same text to the OLED and PicoTTS. Acceptance
would be distinct phrases from the same topic and musical direction, with
each downloaded WAV matching its OLED preview. This scope needs explicit
approval before implementation.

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
