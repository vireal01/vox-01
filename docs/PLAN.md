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
- Device — The earlier observations above are from the preceding image.
  The experiment below exercises the refactored OLED, BOOT and WAV paths.

**Listening check** — The full phrase in the original WAV still needs
listening confirmation. See the latest device evidence in the
[standalone text experiment](#standalone-text-llm-experiment--archived).

## Standalone text LLM experiment — archived

**Approved scope** — Run a small text model offline on the ESP32-S3 and
measure memory and speed. Use the existing OLED, PicoTTS and serial WAV
path to try the generated phrase. This is the text-generation slice of
M5. Controls for topic and direction, DSP and playback are deferred.
See the historical [implementation details](https://github.com/vireal01/vox-01/blob/f318002/docs/ARCHITECTURE.md#optional-on-device-text-generation)
and [build and test commands](https://github.com/vireal01/vox-01/blob/f318002/README.md#try-offline-text-generation).

**Acceptance** — Boot and short BOOT presses generate bounded, distinct
English text on the board. A long BOOT press renders the previewed text
and the Mac retrieves a valid WAV. Record flash use, generation time,
forward throughput and PSRAM before, during and after inference. Check
OLED readability and listen for the complete phrase before closing the
experiment.

**Host** — `PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v`
passed eight tests. The BOOT and WAV header C++20 tests passed with the
SDK include path recorded above. The TinyStories host test from the
[README](https://github.com/vireal01/vox-01/blob/f318002/README.md#try-offline-text-generation) passed with the same
include path and found 31 distinct phrases across 32 seeds. A local
comparison of 5,120 prompt and continuation logits against the pinned llama2.c
reference gave a maximum absolute error of 0.0000153.

**Target** — Both ESP-IDF v5.5.1 builds passed with the pinned PicoTTS
checkout. The local SDK reports `v5.5.1-dirty` because its Wi-Fi
submodule differs from the tag. Wi-Fi was outside both builds. The command
was
`IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "$OUT" -D "SDKCONFIG=$PWD/$OUT/sdkconfig" -D COMPONENTS=main -D EXTRA_COMPONENT_DIRS="$PICO_CHECKOUT" build`.
The baseline used `OUT=build/baseline`. The experiment used
`OUT=build/llm` and added `-D VOX_LLM_ASSETS="$PWD/build/llm-assets"`
before `build`. The images were 1,873,952 and 2,949,072 bytes
respectively. The 3 MiB app partition has 196,656 bytes free with TinyStories.

**On device** — Flashed the experimental build from `build/llm` with
`python -m esptool --chip esp32s3 -p "$PORT" -b 921600 --before default_reset --after hard_reset write_flash @flash_args`.
The ESP32-S3 ran at 160 MHz with 8 MiB PSRAM at 40 MHz. Reset produced one
phrase and a short BOOT signal produced a different phrase. The SH1106
responded at `0x3c` and accepted the display frame. The first waveform
export reset the board with a main-task stack overflow. After increasing
the stack to 6 KiB, a long BOOT signal rendered the preview in 3.499 s
and the Mac received a complete 69,548-byte WAV. `afinfo` reported mono
PCM16 at 16 kHz and 2.172 s. Local Whisper tiny.en, run with
`whisper-cli -np -nt -ng -l en -m "$WHISPER_MODEL" -f "$WAV"`, transcribed
the exact preview, “The little birdie was filled with water.” Another
short BOOT signal generated a third phrase after the download.

| Final device run | Setup | Inference | Forward passes/s | Free PSRAM before / active / after |
| --- | ---: | ---: | ---: | ---: |
| On reset | 190 ms | 759 ms | 25.00 | 8,384,652 / 7,253,124 / 8,384,652 B |
| Short BOOT before TTS | 190 ms | 680 ms | 24.97 | 8,383,524 / 7,251,996 / 8,383,524 B |
| Short BOOT after TTS and export | 190 ms | 720 ms | 24.97 | 6,941,724 / 5,810,196 / 6,941,724 B |

**Source layout** — Firmware files are grouped by responsibility within
the existing `main` component. After the move, the three C++ host tests,
all eight Python WAV tests and both target builds passed using the
commands above and the updated TinyStories source path in the README.
Image sizes were unchanged. The on-device observations above were
collected before the source move.

**Story replay with a 128-token window** — The same text-generation
experiment now continues the recent English story on each short BOOT
press. A reset begins a fresh story. The preview and WAV contain the
new sentence. The window leaves room for up to 32 new tokens and evicts
complete old sentences when needed.

- Host — The three C++ tests and eight Python tests passed with the
  commands above and the TinyStories source path in the README. The
  TinyStories test found 31 distinct openings and exercised history
  eviction through 107 forward passes in one turn. It also passed with
  `-fsanitize=address,undefined -fno-sanitize-recover=all`.
- Target — Both ESP-IDF builds passed using the commands above. The
  baseline is 1,873,952 bytes. The story build is 2,949,824 bytes and
  leaves 195,904 bytes in the app partition.
- Device — Flashed with the same esptool command and used the USB-UART
  bridge's BOOT and reset lines. The story reached seven sentences,
  evicted 16 tokens, rendered the current preview to a 53,676-byte
  mono PCM16 WAV at 16 kHz, and continued after export. Local Whisper
  transcribed “The frog was not sad.”, the exact preview. Reset restored
  a six-token opening context. Generation used 1,257,480 bytes of PSRAM,
  which returned to the free heap after each turn.

| Story input | Setup | Inference | Total |
| --- | ---: | ---: | ---: |
| 6 tokens on reset | 190 ms | 639 ms | 829 ms |
| 84 tokens before eviction | 190 ms | 4,980 ms | 5,170 ms |
| 87 tokens retained after eviction | 190 ms | 4,670 ms | 4,860 ms |

**Background text preparation during synthesis** — Rendering the current
preview requests one continuation in a separate FreeRTOS task. The next
short BOOT press takes the prefetched result or waits for it. Re-rendering
the current sentence keeps that one pending result. The latest synthesized
WAV remains available after the OLED advances.

- Host — The three C++ tests and eight Python WAV tests passed with the
  commands retained above and the README source path.
- Target — Both ESP-IDF builds passed with the commands above. Image sizes
  are 1,873,968 bytes for the baseline and 2,950,576 bytes for TinyStories.
- Device — Flashed with the esptool command above. The first continuation
  was ready 1.81 s before TTS completed. A repeat hold rendered the same
  sentence and queued no additional continuation. A short press then used
  the prefetched phrase immediately. After the OLED advanced, USB export
  returned the previous 90,924-byte mono PCM16 WAV (16 kHz, 2.840 s).
  Local Whisper transcribed the previous preview exactly.
- Device — On the subsequent render, TTS finished after 4.008 s while the
  next continuation was still running. A short BOOT press after that
  render waited 0.39 s for the continuation. Concurrent inference achieved
  9.80 and 12.12 forward passes/s in the two measured turns.

**Next action** — Check readability on the physical OLED and listen to
the saved WAV. Evaluate story continuity over several sessions. The
recorded pass demonstrates history reuse and eviction, with some
awkward grammar remaining in model output.

## Procedural text generation — local verification

The owner approved procedural text for MVP1 production. The standalone
TinyStories experiment is archived with its original evidence. The
[architecture](ARCHITECTURE.md#procedural-text-generation) describes the
text contract, and the [README](../README.md#edit-procedural-text-packs)
describes content authoring.

**Host** — Python unittest discovery passed all 12 available tests
(the character artwork test class requires external artwork assets).
C++20 host tests passed for the procedural generator (1,000 phrases per
pack), topic selection, preset/FIFO behavior, CMU visibility and the
standalone TinyStories model. Compiling the same JSON twice produced
identical tables.

**Target** — ESP-IDF v5.5.1 built the Pico/Formant/PSOLA profile with
`IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/local build`
using a clean profile with the pinned PicoTTS and TinyTTSTools checkouts.
The image map contains no TinyStories inference or embedded checkpoint
and tokenizer names.

**Next action** — Verify the OLED labels, topic changes, Trigger/Repeat and
engine playback on ESP32-S3. Measure generator p95 latency and peak heap/PSRAM
and listen to the packs on Pico, Formant and PSOLA. The owner will run device
checks.

## PCM5102A local speech playback — verified

**Approved scope** — Play the finished PicoTTS mono PCM buffer through
PCM5102A using the reserved I²S GPIOs, with USB WAV export for the same
render. This is the local playback slice of M3. See the [DAC wiring](../components/pcm5102a.md)
and [playback steps](../README.md#select-a-topic-and-play-through-pcm5102a).

**Acceptance** — A long BOOT press renders and plays the displayed phrase
through the DAC. The last render is still downloadable as a WAV.
Record firmware and hardware evidence separately.

**Host** — The three C++ tests and eight Python tests passed with the
commands and updated source paths recorded above.

**Target** — Both ESP-IDF v5.5.1 builds passed with the same baseline
and TinyStories commands above. Images were 1,898,688 and 2,975,296 bytes.
The TinyStories image leaves 170,432 bytes in the 3 MiB app partition.

**On device** — Flashed the TinyStories image with the esptool command
recorded above. Two long BOOT signals submitted 33,152 and 43,520 frames
to I²S at 16 kHz. The driver completed in 2.107 s and 2.724 s
respectively. The first WAV download contained the same 33,152 PCM
samples (2.072 s). Local Whisper transcribed “The little birdie was very
excited.”, matching the OLED preview logged for playback.

**Analog output** — The user confirmed that speech is audible through the
connected PCM5102A. The automated test independently covered ESP32 DMA
completion and WAV export.

## Two-entry prepared phrase FIFO — device verified

**Approved scope** — Prepare up to two text/PCM pairs at boot. BOOT plays
the oldest ready pair and immediately requests a replacement while the
current audio plays. Empty triggers are skipped. Keep the most recent
playback available for the existing WAV export.

**Host** — The three C++ tests and eight Python tests passed with the
commands and updated source paths recorded above.

**Target** — Both ESP-IDF v5.5.1 builds passed with the baseline and
TinyStories commands above. Image sizes were 1,899,440 and 2,975,328 bytes.

**On device** — Flashed the experimental build with the esptool command
above. The PCM pool reserved 960,000 bytes across three 10-second
slots. During the measured refill, 5,044,764 bytes of PSRAM remained free
while inference was active.

- An early BOOT press with an empty queue was skipped. The first pair
  took 4.394 s to prepare and the second took another 4.507 s.
- BOOT played phrases 1, 2 and 3 in order. Preparation of phrase 3 began
  at the same logged tick as playback of phrase 1. Phrase 4 also became
  ready before the third trigger.
- The USB download after the second playback contained its 28,416 PCM
  frames (1.776 s). Local Whisper transcribed “She wanted to eat
  cookies.”, matching the second preview while the queue refilled.

**Next action** — Confirm analog trigger-to-sound latency and retrigger
behavior with the new FIFO. The automated test covered the I²S/DMA
path and playback order.


## DEV-01 panel and soldered wiring — design only

**Scope** — Owner approved design-document updates for an EC11 encoder,
Topic/Direction/Randomness menu, analog Volume, mono Audio Out and EOP Out,
plus a BOM and editable wiring design for a solderable, reworkable prototype.
See [panel specification](PANEL-CONTROLS.md),
[BOM](../hardware/BOM/README.md) and [KiCad](../hardware/KiCad/README.md).
This design work does not advance the active milestone or mark M4/M6 complete;
bank selection, output events and DSP remain design work. The separate MVP1
panel check below exercises the soldered inputs.

**Design checks** — KiCad CLI 10.0.8 successfully exported an XML netlist;
all 288 wired pins match the connection table (305 pins total including
explicit NC). `kicad-cli sch erc --exit-code-violations VOX-01-DEV.kicad_sch`
reported zero errors/warnings using the local project/symbol library.
This is a logical wiring check with passive pin models, not electrical or
fabrication sign-off. Reviewed the PDF export; no footprints/PCB are assigned.

**Target build / on device** — Not run for this documentation-only change;
no firmware changed. Board revision, USB 5V path and regulator load, ADC
startup isolation on every reset, protected input levels, EOP and mono
output levels/volume remain pending measurements.

**Next action for this design** — Confirm physical connector and adapter
pinouts, assemble the removable modules and input/output stages on solderable
perfboard, verify power and signal levels without a patch, then implement
controls and playback acceptance only upon approval of the implementation
scope. Keep existing hardware/software baseline operational.

## MVP1 panel input check — device verified

**Scope** — Check left and right EC11 rotation, the encoder switch and
Trigger, Repeat and Voice using the USB console and OLED. See the
[wiring and checks](MVP1-WIRING.md). The panel diagnostic does not change
the scope of the playback and Eurorack milestones.

**Host** — `panel_controls_test` and `boot_button_test` passed after compiling
and running each with the following commands. `SDK_CPP_HEADERS` is the
macOS SDK C++ include path noted above.

```sh
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main "tests/$test.cpp" -o "build/host/$test"
"build/host/$test"
```

**Target** — ESP-IDF v5.5.1 built both profiles with the pinned PicoTTS
checkout and the following command. The TinyStories image was 2,979,456
bytes and the baseline image was 1,903,568 bytes.

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "$OUT" -D "SDKCONFIG=$PWD/$OUT/sdkconfig" -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" -D "VOX_LLM_ASSETS=$LLM_ASSETS" build
```

`OUT` was `build/llm` with `LLM_ASSETS=$PWD/build/llm-assets` for TinyStories.
It was `build/baseline` with an empty `LLM_ASSETS` for the baseline.

**On device** — From `build/llm`, the command below wrote and verified the
bootloader, partition table and app, then reset the ESP32-S3. The USB log
showed OLED initialization, two prepared phrases and all six panel events.
The user confirmed all six OLED messages, including both rotation directions.
The analog playback and retrigger checks remain pending.

```sh
python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash @flash_args
```

### MVP1 OLED orientation

The [MVP1 OLED](../components/sh1106-oled.md) uses a 180° rotation. Both
panel and BOOT host tests still pass. The same ESP-IDF build commands
above passed with images of 1,903,680 bytes for the baseline and 2,979,584
bytes for TinyStories. The application was written and hash-verified on
the ESP32-S3 with the following command from `build/llm`.

```sh
python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash @flash_app_args
```

The USB log confirmed the SH1106 responded at `0x3c` and accepted the
rotation setup and first frame. The panel diagnostic started and the
application logged a TinyStories preview. The user confirmed that the
physical OLED is readable in the new orientation.

### MVP1 Speed and Chaos ADC diagnostics

**Scope** — Read the two [passive potentiometer circuits](MVP1-WIRING.md#потенциометры-speed-и-chaos)
and show their percentages on movement. Audio parameter mapping remains future work.

**Host** — `potentiometer_test`, `panel_controls_test` and `boot_button_test`
passed using the host compile and run commands above. The new test covers
independent limits, dead zones, clamping, smoothing and movement thresholds.

**Target** — Both ESP-IDF v5.5.1 build commands above exited 0. The final
baseline image is 1,921,792 bytes and the TinyStories image is 2,997,712 bytes.

**Initial device sweep** — With both channels at 2.5 dB, USB ADC readings
spanned 0–1,278 mV on Speed and 0–1,057 mV on Chaos. The user confirmed both
percentages changed on the physical OLED. Speed reached the top of the
nominal scale early, so the final configuration uses 6 dB for Speed and
independent endpoint calibration. At the confirmed Speed stop the 6 dB
samples settled around 0.99 V. Chaos settled around 1.05 V. Both low ends
read 0 mV. Brief Speed samples reached full ADC scale during motion, so
the final firmware reports saturation and holds the last valid position.
These are ADC estimates. Comparison with a multimeter remains pending.

**Final device image** — The application update used the `write_flash
@flash_app_args` command recorded above. `esptool` verified the data hash.
After the watchdog restart with both knobs at their upper stops, the USB
log showed Speed at 989 mV (100%) and Chaos at 1,045 mV (100%).
Independent sweeps on the final image reached 0–100% on both channels.
Observed ADC ranges were 0–991 mV for Speed and 0–1,050 mV for Chaos.
The user reported successful cold starts with both controls low, high
and midway. The captured log contains the watchdog boot at the upper
stops and the sweeps. Cold-start evidence is the user's observation.
The analog check remains open until the voltage is checked against a
meter and the intermittent Speed saturation is investigated.

**Physical direction** — Inverted both normalized scales in the board
configuration. The host tests above passed, including inverted endpoints
and smoothing. Both target build commands exited 0 (baseline 1,921,840
bytes, TinyStories 2,997,760 bytes). The same `write_flash @flash_app_args`
command wrote and hash-verified the TinyStories update. USB logs showed
both endpoints for each channel and the user confirmed 0% on the left
and 100% on the right on the physical OLED.

### MVP1 topic selection — checked on device

**Scope** — Select one of 16 topics with the EC11. Confirming a new topic
refills the two-entry prepared-phrase FIFO. Current audio completes, and
Trigger and Repeat use the new selection. The OLED shows the ready count.

**Host** — The four existing control, ADC and WAV header tests passed
using the C++20 commands above. All eight WAV receiver tests passed with
`PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v`.
The [TinyStories host test](https://github.com/vireal01/vox-01/blob/f318002/README.md#try-offline-text-generation)
passed with the pinned assets, including a prompt for each topic.
The menu, hold, and FIFO revision checks passed with sanitizers using
the same macOS SDK include path.

```sh
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-sanitize-recover=all -I main \
  tests/topic_selection_test.cpp main/display/menu_screen.cpp \
  main/display/oled_text.cpp main/text/text_generator.cpp -o build/host/topic_selection_test
build/host/topic_selection_test
```

**Target** — Both ESP-IDF v5.5.1 profiles passed with the pinned PicoTTS
checkout and the build command recorded under the MVP1 panel check.
The baseline is 1,930,768 bytes and TinyStories is 3,007,168 bytes.
The TinyStories profile has 138,560 bytes free in the 3 MiB app partition.

**On device** — Flashed the full TinyStories image built from `03e62c7`
on the ESP32-S3. `esptool` verified the flash data hash. The USB log
confirmed app version `03e62c7`, 8 MiB PSRAM, the SH1106 first frame and
MVP1 controls initialization. TinyStories and PicoTTS prepared two Water
phrases in 6.071 s and 4.706 s. The user tested the build on the connected
panel and reported that it worked. The
[MVP1 panel checks](MVP1-WIRING.md#проверка-органов-управления) list the
individual scenarios for repeatable device testing.

### PicoTTS voice preset evaluation

**Scope** — Render one fixed phrase with eight PicoTTS configurations in
the opt-in firmware. See the [samples and methods](../sample/README.md).

**Host** — The eight WAV receiver tests passed with
`PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -p 'test_*.py'`.
The WAV header, BOOT, potentiometer and panel tests passed with the
C++20 compile and run commands above. The TinyStories test passed with
the [pinned assets and host command](https://github.com/vireal01/vox-01/blob/f318002/README.md#try-offline-text-generation)
using the macOS SDK C++ headers. The Topic Selection host test passed
from the isolated `feature/mvp1-topic-selection` snapshot.

```sh
topic_src="$PWD/build/voice-topic-source"
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I "$topic_src/main" \
  "$topic_src/tests/topic_selection_test.cpp" "$topic_src/main/display/menu_screen.cpp" \
  "$topic_src/main/display/oled_text.cpp" "$topic_src/main/text/text_generator.cpp" \
  -o build/host/voice-topic_selection_test
build/host/voice-topic_selection_test
```

**Target** — ESP-IDF 5.5.1 with the pinned PicoTTS checkout built the
1,826,848-byte preset app using the [experiment command](../sample/README.md#reproduce)
and the offline checkout option. After the final synthesis adjustment,
`IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/baseline build`
and `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/llm build`
passed with the existing profile configuration and produced 1,922,112-byte
and 2,998,048-byte apps. An isolated TinyStories build of the Topic
Selection branch with the shared synthesis and WAV changes linked
successfully.

**On device** — Flashing the preset app with `esptool write_flash
@flash_app_args` verified the written image hash. The documented USB
capture command passed and saved eight 16 kHz mono PCM16 WAVs with
distinct PCM hashes. The [evaluation report](../sample/README.md)
records the timing, gain and pitch controls, heap snapshots and the
nine rail samples in Giant.

A disposable Topic Selection build drove scripted switch and quadrature
samples into the regular panel input handler. On ESP32-S3, TinyStories
and PicoTTS prepared Water and Air phrases, the topic switch refilled
the queue, and I²S completed playback of both topics. Repeat played
the same Air phrase. The standard WAV request returned all 26,240
frames for that repeat over native USB. These checks cover the topic,
queue, PCM and I²S paths with scripted inputs.

The original app partition was backed up before testing and restored with
the following command. The flash hash matched. The board rebooted into
`03e62c7` and generated two Water phrases. That original image logged a
task-watchdog warning while PicoTTS rendered the first phrase and
continued preparing speech.

```sh
python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset \
  --after watchdog_reset write_flash --flash_mode dio --flash_freq 40m \
  --flash_size 16MB 0x10000 build/voice-presets-original-app.bin
```

**Outcome** — The owner approved all eight evaluated configurations for
[MVP1 voice preset selection](#mvp1-voice-preset-selection).

### MVP1 voice preset selection

**Scope** — Main → Voice → Preset selects one of the eight evaluated
PicoTTS configurations. The producer re-synthesizes available texts and
fills the two-entry queue. Current playback finishes and Repeat becomes
eligible after playback under the new selection. See the [usage](../README.md#select-a-voice-preset)
and [device checks](MVP1-WIRING.md#проверка-пресетов-голоса).

**Host** — The BOOT, panel, potentiometer and WAV header host tests passed
using the C++20 commands above. Both menu and FIFO suites passed with
AddressSanitizer and UndefinedBehaviorSanitizer using the Topic Selection
command above for `topic_selection_test` and `voice_preset_selection_test`.
The TinyStories test produced 31 distinct openings with the pinned assets.
`PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v` passed
all eight WAV receiver tests.

**Target** — `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "build/$profile" build`
passed with ESP-IDF v5.5.1 and the pinned PicoTTS checkout for `baseline`
(1,934,672 bytes), `llm` (3,011,040 bytes) and `voice-presets`
(1,827,008 bytes). The TinyStories firmware leaves 134,688 bytes free in
the 3 MiB app partition.

**On device, scripted** — The initial TinyStories test image used
scripted switch and quadrature samples with the regular panel input
handler. The ESP32-S3 refilled to two entries under all eight presets,
kept the same two Water texts across preset-only updates, and switched
rapidly to Air/Giant without publishing any intermediate results. Returning
from Alien to Normal wrapped, and cancelling or reconfirming kept the active
selection and queue. During a Normal-to-Deep change, I²S completed the old
phrase and Repeat was unavailable after it completed. The image's USB
console carried logs and the WAV command was routed to UART0.

The first run also reproduced the existing PicoTTS idle-task watchdog
warning on several long renders. The capture callback now yields
periodically so the idle task can run. Physical panel input interfered
with the scripted rerun. The ESP32-S3 was then flashed with the final
TinyStories firmware using `esptool write_flash @flash_app_args` as recorded
above. The flash hash matched. Boot logs show the first SH1106 frame and
two Normal phrases prepared in 5.696 s and 6.536 s.

**On device, final panel** — The owner confirmed the physical OLED menu,
EC11 navigation and sound when changing presets on the final image. The
USB log independently records encoder turns, taps and holds, and a
Normal-to-Slow change. The two retained Water texts were rendered under
Slow in 8.228 s and 11.226 s, with no watchdog warning in that check.
The [panel checks](MVP1-WIRING.md#проверка-пресетов-голоса) document how
to repeat the acceptance run.

## Clock menu and metronome — implementation, device acceptance pending

**Scope** — Main → Clock provides BPM (40–240, default 120), source selection,
and a Metronome submenu with enable and volume. External* currently uses the
internal source. Sync* and Length* are placeholders. The metronome defaults off;
its click is mixed into the I²S speech stream and remains active across menus.
Settings currently reset on reboot. See [usage](../README.md#clock-and-metronome)
and [audio timing](ARCHITECTURE.md#clock-and-metronome).

**Host** — `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/clock_test.cpp -o /tmp/vox-clock-test && /tmp/vox-clock-test` passed for 40, 120, 137 and 240 BPM and menu navigation. The BOOT, panel, potentiometer, WAV header, topic and voice selection tests passed. `PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v` passed eight tests.

**Target** — ESP-IDF v5.5.1 builds passed with `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/llm build` and the same command with `build/baseline`, using the existing profile configuration and pinned PicoTTS checkout. TinyStories is 3,012,576 bytes and has 133,152 bytes free in its app partition.

**Device** — The final TinyStories application was flashed using `python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash @flash_app_args` from `build/llm`; the flash hash verified. The immediately preceding image (before the OLED asterisk glyph was added) booted and prepared two Water phrases. The owner reported that the device check was fine. Individual scenarios and measurements were not specified, so tempo stability, mixing, and existing Trigger/Repeat and WAV behavior are not independently measured. This image used an I²S sample-frame clock; its behavior during stalls and underruns was not validated. The later clock implementation is recorded below.

### Independent monotonic clock — implementation, measurements pending

**Scope** — An `esp_timer` callback integrates elapsed monotonic microseconds
at the selected BPM, preserving fractional phase across late callbacks and
BPM changes. It publishes the latest beat to the audio task; beats older than
100 ms are dropped rather than replayed after an I²S stall. The click remains
mixed with speech. This decouples beat scheduling from I²S frame production,
though audible timing still depends on callback, audio queue and DMA latency.

**Host** — `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/clock_test.cpp -o /tmp/vox-clock-test && /tmp/vox-clock-test` passed at 40, 120, 137 and 240 BPM, including a delayed callback and a BPM change. BOOT, panel, potentiometer, WAV header, topic and voice selection tests passed. `PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v` passed eight tests.

**Target** — Both ESP-IDF v5.5.1 profiles passed with `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/llm build` and the same command using `build/baseline`, with existing profile configuration and pinned PicoTTS. The TinyStories image is 3,014,112 bytes, with 131,616 bytes free in its app partition.

**Device** — The TinyStories app was flashed from `build/llm` using `python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash @flash_app_args`; its hash verified. USB logs showed potentiometer diagnostics continuing between 18 and 26 seconds after reset. The owner reported that the requested listening check of the metronome during phrase playback and menu navigation was fine. Hardware tempo and analog timing measurements remain open. No clock acceptance is claimed until these measurements and Trigger, Repeat and WAV regression are complete.

**Next action** — Check the new image on the physical panel, measure audible beat intervals and drift while generating and playing speech, and verify Trigger, Repeat and WAV export before accepting phase 1.

### Sync FREE / BEAT — implementation, device acceptance pending

**Scope** — Clock → Sync selects FREE (immediate Trigger/Repeat) or BEAT
(wait for the next observed beat). The main screen shows PENDING while
waiting. Requests with no ready phrase, while busy or already pending are
ignored; changing topic, preset or Sync to FREE cancels the pending request.
A WAV download or a delay of more than one beat also cancels it. The prepared
phrase remains in the FIFO until playback starts.

**Host** — `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/quantized_trigger_test.cpp -o /tmp/vox-quantized-trigger-test && /tmp/vox-quantized-trigger-test` passed state, busy, cancellation, missed-beat, wraparound and Sync menu checks. The clock, BOOT, panel, potentiometer, WAV header, topic and voice tests and eight Python WAV tests passed.

**Target** — Both ESP-IDF v5.5.1 profiles passed with `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/llm build` and the same command using `build/baseline`, with existing profile configuration and pinned PicoTTS.

**Device** — The TinyStories application was flashed from `build/llm` using `python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash @flash_app_args`; its hash verified. USB logs showed two Water phrases prepared. The owner reported that the requested panel check of FREE and BEAT, including Trigger and Repeat with the metronome, worked. Pending cancellation and WAV regression have not been independently confirmed. The app observes beats in its polling loop and sends a playback request to the I²S task; audio onset against the beat, latency, jitter and drift remain unmeasured. Phase 1 clock measurements also remain open.

**Next action** — Verify both modes and cancellation on the panel, then measure the beat-to-audio offset and timing under synthesis and playback before accepting quantization.

## Clock and rhythmic speech — planned MVP1 work

**Basis** — Clock & Rhythmic Speech Implementation Plan supplied by the
owner, with Rhythm Scheduler added to MVP1 by explicit scope approval.
Device acceptance for clock and rhythmic playback remains pending.

**Current baseline** — Topic selection, eight voice presets, PicoTTS,
PCM5102A playback and the two-entry prepared phrase FIFO are implemented;
see the evidence above. Physical panel and preset checks passed as recorded
above. Analog trigger-to-sound latency and retrigger behavior remain open.
Speed/Chaos analog measurements also remain open. The assembled prototype's
conditioned Clock and Trigger inputs are covered below. Analog volume and
CV remain outside this task. The clock, metronome and trigger quantization
implementations are recorded above; phrase-duration synchronization remains pending.

**Execution order and acceptance**

1. **Internal clock (P0, MVP1) — implemented, device measurements pending.** Add an
   independent monotonic high-resolution clock, 40–240 BPM (default 120),
   quarter-note events and drift-resistant scheduling. Add Clock to the main
   menu with BPM editing, Internal source and a beat indicator; remove the
   inactive voice model selector while retaining Preset. Accept when tempo is
   stable and editable on the OLED independently of synthesis and playback.
2. **Trigger quantization (P0, MVP1) — implemented, device acceptance pending.** Add FREE and BEAT,
   pending playback indication, and clock scheduling for Trigger and Repeat.
   Reject requests with no prepared phrase or while pending/playing; cancel a
   pending request when a topic or preset change invalidates its phrase.
   Measure actual audio onset against the beat; accept next-beat playback
   without accumulated timing errors or unexpected delayed playback.
3. **Phrase duration (P0, MVP1) — pending phase 2.** Add FIT and lengths of
   1, 2, 4 or 8 beats. Calculate target duration and resample with fractional
   positions and linear interpolation at the unchanged I²S sample rate.
   Snapshot parameters per phrase, apply later BPM changes to the next one,
   and support Repeat. Measure duration and timing and listen to extreme speed
   ratios. Accept when onset is on the beat and PCM duration matches the
   selected length; pitch changes are permitted.
4. **PicoTTS rhythm research (P1, MVP1 experiment) — may run in parallel.**
   Investigate the pinned engine's pause markup and units, fragment pitch and
   rate, gain accents, explicit phonemes and alphabet, and repeated syllables
   or artificial speech. Render supported cases on ESP32-S3, including pauses
   corresponding to quarter, eighth and sixteenth notes at 120 BPM. Export
   WAVs to `sample/clock/`, document exact markup, parameters, synthesis time,
   memory and limitations, and listen. Do not emulate unsupported features with
   external DSP. Accept a documented set of samples showing supported and
   musically useful capabilities.
5. **Rhythmic speech engine (MVP1) — local verification.** The owner
   approved the Formant/PSOLA scheduler for MVP1. See
   [verification and next action](#rhythm-scheduler--local-verification).
6. **External clock and trigger (assembled prototype) — implementation,
   device acceptance pending.** The owner approved conditioned Clock In and
   Trigger In, explicit source confirmation, and integration with existing
   playback and rhythmic scheduling. See
   [verification and next action](#external-clock-and-trigger--device-verification-pending).

**Engineering and verification** — Keep timing independent of OLED, text
and synthesis; preserve the FIFO, PSRAM strategy and ongoing playback on
configuration changes. Avoid blocking timing-sensitive paths. Add host tests
for timing, scheduling, playback ratios and state transitions; build each
phase independently and record host, target and device evidence separately.
Update the owning documentation after each completed phase. Physical results
require actual hardware measurements.

**Next action** — Verify clock and trigger quantization on device, including tempo
measurements and playback regression. Phase 4
can proceed independently. Continue the existing OLED/listening, analog
latency/retrigger and ADC checks when the relevant hardware is available.

## Rhythm Scheduler — local verification

RHYTHM schedules Formant and PSOLA phonemes and rests before playback.
The producer uses the existing FIFO and cancels pending triggers when
the rhythm settings invalidate the prepared audio. See the [architecture](ARCHITECTURE.md#rhythmic-speech-preparation)
and [operating procedure](../README.md#clock-and-metronome).

**Host** — The clock, quantized trigger, rhythm scheduler, experiment tools
and experiment stream C++20 tests passed. The rhythm test checks all four
patterns on both engines, including 32,000 samples at 120 BPM over four
beats, as well as a 12-beat SPARSE plan at 96,000 samples, capacity
limits, NoFit, actual viseme offsets and rest silence.

**Target** — ESP-IDF v5.5.1 built the Pico/Formant/PSOLA profile with
`IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/local build`
using the pinned PicoTTS and TinyTTSTools checkouts. The duration
profiles are provisional.

**Combined validation** — For each of the four procedural packs, ten
generated phrases passed G2P, scheduling and rendering on both Formant and
PSOLA at 120 BPM with the default four-beat SYLLABLES pattern. All 80 host
renders contained exactly 32,000 samples. Clean ESP32-S3 build commands:

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/production \
  -D "SDKCONFIG=$PWD/build/production/sdkconfig" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" build
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/three-voices \
  -D "SDKCONFIG=$PWD/build/three-voices/sdkconfig" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" build
```

Both commands exited zero. App images are 1,957,056 and 2,098,352 bytes,
respectively. Both link maps are free of TinyStories and its embedded assets.

**Next action** — The owner will listen to Formant and PSOLA and measure
actual onset against the clock at 80/120/160 BPM, render time, heap and
underruns. Verify trigger cancellation, Repeat, and FREE/BEAT on the panel.

## Voice engine experiment — baseline investigation

**Requested scope** — Compare the neural TinyTTS, TinyTTSTools PSOLA and
Formant engines with the same phrases and experimental Pitch/Rate controls.
The existing firmware baseline is PicoTTS, not TinyTTS. PicoTTS remains the normal mode; the owner confirmed that TinyTTS, PSOLA
and Formant are selected inside the experiment. The existing clock/trigger work
and its outstanding acceptance remain recorded above.

**Baseline** — ESP-IDF 5.5.1, en-US PicoTTS, mono signed PCM16 at 16 kHz,
PCM5102A playback and prepared-phrase FIFO. The most recent recorded LLM
image size is 3,014,112 bytes (independent-clock image above); no new
baseline peak memory or trigger-to-audio measurement has been collected.
The app partition is 3 MiB. The upstream TinyTTS recommended model assets
are about 4.21 MB, so fitting all engines requires a new flash layout and
actual budget measurements.

**Dependency investigation** — TinyTTSTools revision
`99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1`; TinyTTS revision
`7ee9c5bd74fc6108fca3e57c6a3acd036c759dc7`. These are investigated
revisions, not yet project dependencies. TinyTTSTools exposes separate
phoneme pitch, speed and duration; duration takes precedence over speed.
Its bundled Arpabet recordings are 8 kHz, so PSOLA output needs conversion
before the existing 16 kHz playback path. The recordings were generated
from MBROLA voices; their redistribution and use terms need independent
verification before distribution. Apache-2.0 for source code alone does
not establish rights to every voice or dictionary asset.

**Host** — TinyTTSTools upstream tests were configured using
`cmake -S /tmp/vox01-tinyttstools -B /tmp/vox01-tinyttstools-check -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA" -DADD_AUDIO_TOOLS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_DESKTOP_MAIN=OFF -DBUILD_TESTS=ON -DCMAKE_CXX_FLAGS="-isystem $SDK_CPP_HEADERS"`, built with `cmake --build /tmp/vox01-tinyttstools-check -j4`, and run with `ctest --test-dir /tmp/vox01-tinyttstools-check --output-on-failure`. Twelve of 14 test executables passed; `test_audio_format_decoder` and the rising-pitch assertion in `test_psola_vocoder` failed. These are upstream host results, not VOX-01 hardware results.

**Adapter host** — `tests/experiment_tools_test.cpp` passed bounded-buffer,
nonzero PCM and slower-rate checks for PSOLA and Formant. The three-engine
host test in [experiment documentation](VOICE-ENGINE-EXPERIMENT.md) passed
with the pinned checkouts and TinyTTS's 16 kHz assets. This is not a device
or listening test.

**Target** — `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "$OUT" -D "SDKCONFIG=$OUT/sdkconfig" -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO" -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D "VOX_TINYTTS_DIR=$TINY" build` passed with ESP-IDF 5.5.1. The adapter objects compiled, but the firmware does not call them and the linker can discard them. No model data is embedded. The 1,938,368-byte image is therefore not a three-engine firmware size measurement. A second link forced the common adapter into the image and passed at 2,232,192 bytes without TinyTTS model data; it is still not an operational three-engine firmware.

**Listening** — The owner heard the initial host samples and wants to keep
both PSOLA and Formant while improving intelligibility. Their default G2P
mispronounced three of four words in the test phrase relative to the full CMU
dictionary. Full-dictionary and slower/no-word-pause host samples were made
for comparison; user evaluation remains pending.

**Device** — No experiment firmware has been flashed and no new hardware
measurements or device listening results have been collected.

**Next action (TinyTTS neural voice)** — Its host adapter remains separate
from the firmware. If that voice is pursued, connect it to the firmware, load
and budget model assets, make allocation failures recoverable, and verify it on
device. Investigate upstream test failures and verify voice-data rights before
distributing assets. PSOLA/Formant firmware status is recorded below.

### Streaming phoneme experiment — firmware integration, device verification pending

**Scope** — The owner supplied a streaming plan: compare PhonemeVocoder and
PSOLA using the same G2P and recordings, then update PSOLA/Formant parameters
on phoneme boundaries without rebuilding the phrase. Preserve PicoTTS and the
existing audio path. See [experiment details](VOICE-ENGINE-EXPERIMENT.md).

**Host** — `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -I main -I "$TOOLS/src" tests/experiment_stream_test.cpp main/audio/experiment_tools.cpp -o /tmp/vox-stream-test && /tmp/vox-stream-test` passed control-snapshot, bounded sink chunk, cancellation and output-duration checks. The corresponding `experiment_tools_test.cpp` command passed PhonemeVocoder and pitch-rejection checks. Host comparisons for the three plan phrases emitted no full-scale PCM samples; no analog output was tested.

**Target** — `IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "$OUT" build` passed with the prior recorded ESP-IDF 5.5.1 experiment configuration. The new source compiled; the render interface was forced into the link, but the streaming function is not yet called by firmware and may be discarded. The 2,236,752-byte image has no TinyTTS model data and is not an operational four-engine build.

**Device** — No new firmware flashed. Menu selection, asynchronous ADC
snapshot, bounded I2S backpressure, underrun reporting, safe retrigger and
physical timing/memory verification are not implemented or validated.

**Next action (host prototype stage)** — Firmware wiring is recorded in the
integration update below. Device flash and verification remain pending.

**Firmware integration update** — TinyTTSTools is connected with Formant
and PSOLA renderers. The phrase producer calls the complete-phrase renderer
once and captures its PCM into the existing PSRAM slot. The Voice button
cycles Pico → Formant → PSOLA → Pico. The Voice row shows the selected renderer
in the main menu; the separate Voice/preset screens and Pico presets have been
removed. Formant and PSOLA use the three pots for pitch (80–220 Hz), speed
(0.5–2.0) and voicing (0–1); Voice no longer switches them to F0 contour
controls. Formant volume is 0.7 and PSOLA volume is 1.0. Pot and renderer
changes invalidate queued renders; audio already playing is unaffected. See
[control mapping](FORMANT-CONTROLS.md).

**Target** — ESP-IDF v5.5.1 build passed with TinyStories, PicoTTS and
TinyTTSTools; the command was
`IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/ttstools -D "SDKCONFIG=$PWD/build/ttstools/sdkconfig" -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D "VOX_LLM_ASSETS=$LLM_ASSETS" build`, with the pinned checkouts and model assets set as described in the README and experiment guide.
The final image is 0x2fece0 bytes in the 3 MiB app partition, leaving 0x1320 bytes;
the partition is nearly full. CMU was not included because its generated bank
is not present in this checkout. The previous PicoTTS + TinyStories + CMU
image was 9,058,752 bytes in a 12 MiB partition, so the combined build appears
to fit, but the CMU + TinyTTSTools target combination has not been built.

**Device** — Flashed the app image at offset `0x10000` on the ESP32-S3 rev
0.2 and verified the image hash; the existing partition table was preserved.
The serial log showed TinyTTSTools selection and a PSOLA phrase prepared in
5.536 s. That first image triggered the task watchdog during synthesis, so a
bounded-chunk `vTaskDelay(1)` yield was added and the rebuilt image was flashed
again with a verified hash. The latest flashed image adds live overlay labels
and values for the active TinyTTSTools controls (Pitch/Speed/Voicing or
F0 Start/Mid/End while Voice is held). That capture did not include another
TinyTTSTools render or a physical check of displayed values. The renderer-cycle
update below replaces the old Voice hold behavior.

**Implementation experiment** — The owner requested matching the host
complete-phrase call pattern, because the host samples sounded better than
PSOLA on the ESP32. The firmware now passes a phrase-wide settings snapshot to
`sayPhonemesWithParams` once instead of manually calling the stream adapter
and refreshing ADC values at each phoneme. The upstream PSOLA/Formant default
implementation of `sayPhonemesWithParams` still synthesizes each phoneme in
isolation; this change tests fixed controls and the adapter call path, not
cross-phoneme acoustic context. The yield callback runs after PCM writes.
**Host** — Existing `experiment_tools_test.cpp` and
`experiment_stream_test.cpp` host checks passed after the change. The latter
continues to cover the retained streaming API.

**Target** — The TinyTTSTools profile was rebuilt with
`IDF_COMPONENT_MANAGER=0 IDF_TARGET=esp32s3 idf.py -B build/ttstools -D "SDKCONFIG=$PWD/build/ttstools/sdkconfig" -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D "VOX_LLM_ASSETS=$LLM_ASSETS" build`.
`main/audio/experiment_tools.cpp` uses `-Os` so PSOLA/Formant run optimized
even with the debug firmware configuration. The final image is 0x2fd950 bytes
in the 3 MiB app partition, leaving 0x26b0 bytes free. `-O2` was tested but
exceeded the partition by 0x590 bytes.

**Device** — The app was flashed at offset 0x10000 using esptool with
`--verify`; the image hash was verified. USB serial showed continuing ADC
diagnostics at 18–34 seconds after reset, with no watchdog reset in that
capture. A subsequent PSOLA render of “The water flowed toys in the garden.”
took 49.469 seconds for 49,280 output frames. TinyStories inference took 747 ms
in the same phrase preparation. After flashing a `-Os` DSP build, another
phrase took 46.893 seconds for 44,512 frames, so compiler optimization alone
did not resolve the delay. The cause was the yield callback running after
every `Print::write`; upstream outputs silence one sample at a time. The
callback is now throttled to once per 1,024 output samples. This fix was
built and flashed. TinyTTSTools phrase preparation then took 3.010 s for
38,352 output frames (2.40 s audio), 6.036 s for 70,944 frames (4.43 s), and
7.170 s for 67,248 frames (4.20 s). Trigger and Repeat remained responsive;
no watchdog reset appeared in the captured interval. The final image is
0x2fd950 bytes, leaving 0x26b0 bytes in the app partition.

**Next action** — Render the same text on the host and device with fixed
controls, then compare their WAVs by listening. Check the renderer cycle,
Formant/PSOLA controls, playback and WAV export. Measure memory as well as time.
Retain the CMU profile separately until the combined asset build is verified.

**Latest Voice UI update (owner-approved)** — The Voice button now advances
Pico → Formant → PSOLA → Pico on each press. Holding it does not change control
assignments. The main menu shows the active renderer inline and has no Voice
submenu or Pico preset selector. The three pots continue to control Pico
Pitch/Rate/Gain or Formant/PSOLA Pitch/Speed/Voicing.

**Target** — `ninja -C build/ttstools` passed. The 0x2fd4d0-byte app leaves
0x2b30 bytes in the 3 MiB application partition.

**Device** — The app was written at 0x10000 with `esptool --verify`; image
SHA-256: `202134c23c7b711f702c551c6705ad22e39fcd03b1b0a535cf0a7f9a8d138941`.
The board hard-reset after flashing. Physical confirmation of all three Voice
button states and audio remains pending.

**Pico Rate limit update** — Limited the Pico Rate potentiometer to 20–250%
(end-to-end) while retaining the engine/API's broader supported range. The OLED
shows the same mapped value.

**Target** — `ninja -C build/ttstools` passed. The 0x2fd4c0-byte app leaves
0x2b40 bytes in the 3 MiB application partition.

**Device** — App written at 0x10000 with `esptool --verify`; SHA-256:
`10defae66fe3cb2a07234c76f89b38993cfd1d90e01327c4449f96126c8a23d4`.
The board hard-reset after flashing. Physical confirmation of the 250% endpoint
remains pending.

**Next action** — Press Voice through all three renderers, confirm the inline
name on the OLED, and listen to Formant and PSOLA with the fixed knob mapping.

### CMU SLT embedded experiment — evaluated, not selected

**Outcome** — The owner evaluated CMU SLT and prefers PicoTTS's sound.
CMU is not selected for the product voice set, and further device acceptance
work for this experiment is closed. Its optional firmware profile remains a
record of the experiment; the current Voice-button cycle remains
Pico → Formant → PSOLA → Pico. CMU used a generated one-unit-per-pair bank,
not the earlier phrase-specific contextual selector. TinyTTS, PSOLA and
Formant remain separate experiments; see
[build and selection](VOICE-ENGINE-EXPERIMENT.md#cmu-slt-firmware-experiment).

**Host** — `tests/cmu_menu_test.cpp` passed menu confirm/cancel, FIFO invalidation
and stale-entry rejection with `-DVOX_CMU=1`. `tests/cmu_diphone_test.cpp`
passed valid text, invalid bank, empty text and buffer-overflow checks against
the generated bank. All 48 built-in fallback phrases rendered with the tested
bank after adding silence-bridge fallback for missing pairs. The clock and voice
preset host checks and eight Python WAV tests passed. These checks do not prove
coverage of arbitrary generated text or quality on the device.

**Target** — ESP-IDF 5.5.1 built TinyStories + Pico + CMU using the documented
CMU configuration. Bank: 1,305 pairs, 4,190,728 bytes. Firmware image:
9,058,752 bytes, in a 12 MiB factory partition on the 16 MiB board. Host assets
and the raw corpus are not versioned. The CMU voice's normal speed and pitch
are fixed; per-phoneme controls remain future work.

**Device** — Board identified as ESP32-S3 rev 0.2 with 8 MiB PSRAM. A full
flash backup was read before changing partitions. The first CMU build and
partition table were flashed with verified hashes. USB logs showed Pico
preparation, a panel selection to CMU, and preparation of four CMU Water
phrases; the first two prepared from retained text took 68 and 30 ms. The
owner confirmed that CMU was audible after triggering. Trigger and Repeat
button events were observed, but individual playback completions, WAV export,
listening quality, resource peaks and long-run memory stability were not
measured. During a later TinyStories inference, free PSRAM was reported as
6,302,132 / 5,044,652 / 6,302,132 bytes before / active / after, with
333,603 bytes internal free. A final image updated the main-screen voice label;
the application was flashed with verified hash and the subsequent USB log
showed a Pico phrase prepared after reboot. The screen label was verified by a
host framebuffer test, not independently read from the panel. A subsequent
host-tested fix discards a failed CMU text instead of retrying it indefinitely;
that fix passed the target build but has not been flashed or tested on device.

No further CMU firmware, panel, playback or WAV checks are planned unless the
owner reopens the experiment.

### Third potentiometer — implementation, verification pending

Tone is read on GPIO3 / ADC1_CH2 alongside Speed and Chaos, with the same
filter and diagnostic logging. Its measured left stop initially displayed 3–4%; the upper travel limit was
changed from 1045 to 1005 mV to bring that endpoint to 0%. its actual wiring and board schematic remain unverified. GPIO3
is also a strapping pin. See [wiring and calibration](MVP1-WIRING.md).

**Host** — `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/potentiometer_test.cpp -o "$POT_TEST" && "$POT_TEST"` passed with the macOS SDK C++ headers. `PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v` passed all eight tests. These do not test ADC hardware.

**Target** — `IDF_COMPONENT_MANAGER=0 idf.py -B build/llm build` passed with ESP-IDF 5.5.1 and the existing TinyStories and Pico configuration. The 3,015,248-byte image leaves 130,480 bytes in its app partition.

**Pico controls update** — With explicit owner approval, the three pots now map
left-to-right to the top-to-bottom controls: left Pitch (50–200%), center
Rate (20–250%), right Gain (0–200%, centered on the normal 100% level). Pot movement invalidates
queued Pico phrases; OLED overlays show the effective values. The Voice
button cycles renderers and does not change Pico controls. Gain is kept within a practical range around the
engine's normal level.

**Target** — `ninja -C build/ttstools` passed with the existing ESP-IDF 5.5.1
configuration. The 0x2fdbe0-byte image leaves 0x2420 bytes in the 3 MiB app
partition.

**Device** — The app was written at 0x10000 with `esptool --verify`; image
hash: `5e9036cd4ce319bac5f0d8713f178459352f7aa05867b0016b80d913bd403a47`. The board hard-reset and USB logs showed Pico
phrases preparing. ADC logs showed Speed and Chaos readings changing; Tone
stayed at its reported endpoint. The OLED values and audible control response
were not independently observed. Tone wiring and direction remain to be checked.

**Next action** — Confirm on the panel that the corrected left/center/right
mapping updates the top/middle/bottom values and adjust the expected Pico
sound parameters.
Verify Tone travel and wiring.

### Voice engine OLED images — implementation, visual acceptance pending

**Approved scope** — The owner approved adding the supplied 128 × 64 images
for Pico, Formant and PSOLA. Show the selected engine's thinking image during
text/PCM preparation, its speaking image during playback, and the existing menu
when neither is active. Speaking has priority if playback overlaps preparation.

**Implementation** — The six monochrome PNGs are checked in as SH1106 page
bitmaps in `main/display/engine_artwork.hpp`. The phrase producer publishes its
render state atomically; display updates remain in the app task.

**Target** — ESP-IDF 5.5.1 build passed with the TinyStories + TinyTTSTools
configuration using the existing `build/ttstools` setup and Ninja. Image size
is 0x2fef60 bytes; 0x10a0 bytes remain in the 3 MiB app partition.

**Device** — Flashed the bootloader, app and partition table to the ESP32-S3
on `/dev/cu.usbmodem14301` with esptool `--verify`. The device was identified
as ESP32-S3 revision 0.2 and hard-reset after writing. Physical confirmation
of all three character/state pairs and return to menu remains pending.

**Next action** — Check the OLED during phrase preparation and playback for
Pico, Formant and PSOLA, then confirm that the menu returns while idle.

### VOX-20 character lip sync — firmware implemented, device acceptance pending

**Implementation** — The supplied packed mouth assets replace static speaking
frames. Formant/PSOLA append viseme events at each production phone render's
actual output sample offset; Pico uses a 50 ms gated amplitude envelope. The
app uses the I²S cursor with a 32 ms DMA correction and sends only the changed
mouth pages, capped at 20 Hz, over the existing 100 kHz SH1106 bus. Redundant consecutive poses
are merged. No partition change or flash was performed.

**Host** — `tests/viseme_test.cpp` passed all ARPAbet groups, stress digits,
silence/unknown fallback, merge and boundary lookup. `tests/experiment_tools_test.cpp`
passed with assertions that Formant and PSOLA timelines start at zero, remain
ordered and end within rendered PCM. `VOX_CHARACTER_ASSET_DIR=ASSET_DIRECTORY
python3 -m unittest tests/test_viseme_assets.py -v` reconstructed all 15 PNG
frames from the supplied base/patch data exactly. `tools/import_visemes.py`
reproduced the checked-in header byte for byte.

**Target** — The ESP-IDF 5.5.1 TinyStories + TinyTTSTools target build passed
with the existing 3 MiB app partition. The image is 0x2ffd80 bytes; 0x280
bytes remain. `sdkconfig` selects 16 MiB flash; the prior physical device log
reported 16,777,216 bytes. Static timelines add 3,852 bytes across the three
phrase slots. Runtime heap delta was not measured.

**Device** — Identified ESP32-S3 rev 0.2 with 16 MiB flash and 8 MiB PSRAM.
Wrote only the app at `0x10000` using the existing `flash_app_args` workflow;
`esptool --verify` confirmed the image hash
`14a0a35c6edb25e98aa3b244a4e564f870a01324aaac86c8af97e1142191b331` and
the board hard-reset. Boot logs reported the expected 3 MiB factory partition;
the SH1106 responded at `0x3c` and accepted its full initial frame. The I²C
driver emitted a pull-up resistance warning. Two Pico phrases were prepared
successfully (52,416 and 51,008 frames). The captured log contained no
Trigger/Repeat or playback-start event, so it does not exercise mouth
animation. OLED pose visibility, transfer duration, audio-to-mouth offset,
sound/dropout regression, repeat, rapid triggers and overlay behavior remain
unverified on hardware.

**Voice-switch crash — fixed and verified on device** — The previous image
rebooted on Pico → Formant with an MMU fault in `gdma_default_tx_isr`.
The decoded Core 1 trace put the stack pointer for `vox_prepare` below the
6 KiB stack while Formant was generating samples. The DMA handler read a
corrupted channel pointer. TinyTTSTools builds now reserve 12 KiB for
`vox_prepare`, and viseme resets clear the event count in place. The
diagnostic OLED handoff and idle-write suppression were removed.

**Host** — `viseme_test`, `experiment_tools_test` and `experiment_stream_test`
passed. Commands used the macOS SDK C++ headers (`SDK_CPP_HEADERS`) and the
pinned TinyTTSTools checkout (`TOOLS`).

```sh
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/viseme_test.cpp -o "$OUT/viseme_test" && "$OUT/viseme_test"
for test in experiment_tools_test experiment_stream_test; do
  c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -I main -I "$TOOLS/src" "tests/$test.cpp" main/audio/experiment_tools.cpp -o "$OUT/$test" && "$OUT/$test"
done
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -p test_fetch_wav.py -v
```

All eight WAV receiver tests passed.

**Target** — `ninja -C build/ttstools` exited 0 with ESP-IDF 5.5.1.
The image is 0x2ffd60 bytes and leaves 0x2a0 bytes in the app partition.
With the same ESP-IDF environment, `IDF_COMPONENT_MANAGER=0 ninja -C build/baseline`
also exited 0 (0x1dbf60 bytes).

**Device** — From `build/ttstools`, wrote and verified the app at 0x10000
with `python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash --verify @flash_app_args`.
Image SHA-256: `7f4260cfc30041050bc5a52b0c9a075f8f2e9b39df64beff811fed670e51903c`.
The USB log covered Pico → Formant → PSOLA → Pico, with prepared PCM and
Trigger events for all three renderers and no panic or reset during the test.
The owner confirmed the panel test passed.

**Pico A2 artwork and closed-mouth regression** — Pico uses the new closed
face during preparation and restores the mouth from the engine's base when
playback returns to closed. A state or engine transition takes priority over
a partial OLED write. See [display architecture](ARCHITECTURE.md).

**Host** — With `VOX_CHARACTER_ASSET_DIR` set to the extracted Pico package,
`PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v` passed
nine tests. `python3 "$VOX_CHARACTER_ASSET_DIR/verify_transitions.py"` passed
25 byte-exact ordered transitions. The importer reproduced all five supplied
Pico arrays, and the Formant and PSOLA declarations matched HEAD exactly.
The `viseme_test`, `experiment_tools_test` and `experiment_stream_test`
commands above passed again. The production display test passed all 75
ordered transitions, checked unchanged bytes outside the mouth rectangles,
and verified the thinking frames. Full/partial redraw priority was checked
by source inspection.

```sh
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/character_viseme_test.cpp main/display/menu_screen.cpp main/display/oled_text.cpp -o build/host/character_viseme_test && build/host/character_viseme_test
```

**Target** — With ESP-IDF v5.5.1-dirty active,
`IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` both exited 0. The images
are 0x2ffb00 and 0x1dbcf0 bytes respectively. TinyTTSTools has 0x500 bytes
free in the existing 3 MiB app partition.

**Device** — With owner approval, flashed the TinyTTSTools app at
`0x10000` via USB with the `write_flash --verify @flash_app_args` command
above. Esptool verified the write and reset the ESP32-S3. Image SHA-256:
`ae4e9a2c8a4e602bd14a5381482fde3c81a8b6b53e7ec376d4fe6766f4706d25`.
Post-reset serial logs showed a prepared Pico phrase (38,464 frames), a
Trigger press and subsequent text generation.

**Avatar and menu timeout** — The avatar is the default OLED screen. An
encoder press opens the main menu. Encoder activity keeps it open and
10 seconds without encoder activity returns to the avatar. The menu takes
priority while open.

**Host** — The `character_viseme_test` command above passed all 75
transitions again. An ad hoc C++20 check of `Menu::open_main()` confirmed
that it returns from a submenu and preserves the selected topic and main
menu row. `c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main tests/panel_controls_test.cpp -o build/host/panel_controls_test && build/host/panel_controls_test`
failed at line 32. The test and panel decoder inputs match HEAD.

**Target** — `IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` both exited 0.
The new app images are 0x2ffba0 and 0x1dbd80 bytes. TinyTTSTools has 0x460
bytes free in the app partition.

**Device** — Flashed the updated TinyTTSTools app at `0x10000` via USB
with `write_flash --verify @flash_app_args`. Esptool completed verification
and reset the ESP32-S3. Image SHA-256:
`81aaa75bd86f4c0a42f45c3fce43dccdc0b74641fd27cd983e0b51bc84cee9d9`.
The USB boot log showed the SH1106 responding at `0x3c`, the first frame
sent, panel controls ready and a prepared Pico phrase (60,544 frames).
The I²C driver emitted the same pull-up warning as before.

**Open menu by turning** — The first encoder detent now opens the main
menu, moves the selection and starts the same 10-second timer.
`IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` both exited 0.
The new app images are 0x2ffb90 and 0x1dbd70 bytes.

**Device** — Flashed the TinyTTSTools app at `0x10000` via USB with
`write_flash --verify @flash_app_args`. Esptool confirmed the data hash
and reset the ESP32-S3. Image SHA-256:
`863a1ca561402d0d60ea2af6d8ad7ba1f32bd89830dd69209f277bd80b32198e`.
The USB boot log showed the SH1106 responding at `0x3c`, the first frame
sent, panel controls ready and a prepared Pico phrase (47,616 frames).
The I²C driver emitted the same pull-up warning as before.

**Potentiometer overlay** — Pot movement shows the current control values
over the avatar or open menu, including during playback. Each detected
change renews the one-second timeout. The 10-second menu timer continues
independently. Both target builds passed with
`IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline`. The app images are
0x2ffb20 and 0x1dbd10 bytes. The device is still running the preceding image.

**Clock-synced gaze** — Pico, Formant and PSOLA share their speaking base
across idle, preparation and playback. Both pupils follow the effective beat
through left, center and right while the mouth keeps its existing sample
timeline. See [display architecture](ARCHITECTURE.md). External clock
acceptance remains blocked because `EXT*` is a placeholder.

**Asset host** — From the extracted gaze package, `python3 verify_assets.py`
passed all 675 ordered transitions. Compiling `validate_header.cpp` with
C++20 and running the binary from the package root passed. All three source
base SHA-256 hashes and twelve existing mouth patches matched the package.
The already-integrated Pico A2 artwork was retained.

**Production host** — The two display tests passed 675 combined transitions
in both application orders and 75 mouth transitions respectively.
`character_gaze_test` also checked frame equality at idle, clock holds,
skipped beats and wrap. `clock_test`, `quantized_trigger_test` and
`viseme_test` compiled and passed. Python discovery with the earlier Pico
package via `VOX_CHARACTER_ASSET_DIR` passed all nine tests. The OLED write
order, visibility guards and failure handling were checked by source review.

```sh
for test in character_gaze_test character_viseme_test; do
  c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main "tests/$test.cpp" main/display/menu_screen.cpp main/display/oled_text.cpp -o "build/host/$test"
done
build/host/character_gaze_test "$VOX_GAZE_ASSET_DIR"
build/host/character_viseme_test
for test in clock_test quantized_trigger_test viseme_test; do
  c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main "tests/$test.cpp" -o "build/host/$test" && "build/host/$test"
done
```

**Target** — `IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` both passed with
ESP-IDF v5.5.1-dirty. App sizes are 0x2ff680 and 0x1db880 bytes.
TinyTTSTools has 0x980 bytes free in its app partition.

**Device** — Flashed the gaze build's TinyTTSTools app at `0x10000` via
USB with `write_flash --verify @flash_app_args`. Esptool confirmed the data
hash and reset the ESP32-S3. Image SHA-256:
`fb2e3c117f102ebacbc9a62bb4af7e324fc71e19a2973ea0e691d4fe882a7ae4`.
The USB boot log showed the SH1106 at `0x3c`, the first frame sent, panel
controls ready and two prepared Pico phrases (32,768 and 33,984 frames).
The I²C driver emitted the previous pull-up warning. Visual gaze and lip-sync
acceptance remains pending.

**Five-beat gaze cycle** — The phase now follows left, center, right,
center, left, with two successive left beats at the cycle boundary.
`build/host/character_gaze_test "$VOX_GAZE_ASSET_DIR"` passed the updated
clock sequence, skipped beats, counter wrap and all 675 display transitions.
`IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` both passed. The new
images are 0x2ff6b0 and 0x1db8a0 bytes.

**Device** — Flashed the TinyTTSTools app at `0x10000` via USB with
`write_flash --verify @flash_app_args`. Esptool confirmed the data hash
and reset the ESP32-S3. Image SHA-256:
`27691a5d40aadf632462f2df03ddd766210ca115d1a25be8f17c39055e284152`.
The USB boot log showed the SH1106 responding at `0x3c`, the first frame
sent, panel controls ready and two prepared Pico phrases (23,808 and
23,040 frames). Visual acceptance remains pending.

**Four-beat gaze cycle** — Left, center, right and center repeat with
one beat per pose. The owner observed the two-beat left hold in the previous
image and requested its removal.
`build/host/character_gaze_test "$VOX_GAZE_ASSET_DIR"` passed the new phase
sequence and all 675 display transitions.
`IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` both passed. The new
images are 0x2ff660 and 0x1db860 bytes.

**Device** — Flashed the TinyTTSTools app at `0x10000` via USB with
`write_flash --verify @flash_app_args`. Esptool confirmed the data hash
and reset the ESP32-S3. Image SHA-256:
`8f402bf08009d87279fc62e3dee4d2ba59e7fb5b87557af03b0e033078543789`.
The USB boot log showed the SH1106 responding at `0x3c`, the first frame
sent, panel controls ready and two prepared Pico phrases (32,512 and
40,320 frames). Visual acceptance remains pending.

**Next action** — Verify the following on the 128×64 SH1106:

- At boot and during preparation, Pico shows A2 with a closed mouth.
- At 60, 120 and higher BPM, verify that left, center, right and center
  repeat on successive internal beats for all three engines. Repeat with the metronome muted
  and in both FREE and BEAT. Check that menu and engine transitions preserve
  phase and that Formant and PSOLA keep the same face during playback.
- Observe gaze and lip sync together, with special attention to Pico's
  small pupil movement and to lingering pixels or audio dropouts. Measure
  the OLED eye and mouth writes separately if instrumentation is available.
- Open the main menu with a press, then try opening it with a turn after
  it closes. Turn it near the 10-second deadline and check that the timeout restarts. Let it expire both at idle
  and during playback, and verify that the avatar returns in the current pose.
- Turn a potentiometer with the avatar visible and again with the menu open.
  Verify that values appear immediately, stay visible while changing and
  give way to the previous screen one second after the final change.
- During playback, check all five poses and returns to closed mid-phrase.
  Use P/B/M, A, E/I, O/U and F/V to exercise the phoneme-driven engines.
  Check head stability, readability, ghost pixels and page flicker.
- Measure partial transfer duration, update frequency and audio-to-mouth
  offset. Pico sends 72 image bytes plus I²C overhead per mouth update.
  Check synthesis and playback timing and listen for audio dropouts.
- Exercise Trigger, Repeat, rapid triggers, overlays and phrase preparation.
  Cycle Pico → Formant → PSOLA → Pico and verify the return to the menu.

## External clock and trigger — device verification pending

**Scope** — The assembled prototype's inputs use the shared Trigger handler
and beat publisher. See [usage](../README.md#clock-and-metronome) and
[clock architecture](ARCHITECTURE.md#clock-and-metronome).

**Host** — With the macOS SDK C++ include directory as `SDK_CPP_HEADERS`,
the following command passed for `clock_test`, `quantized_trigger_test`,
`panel_controls_test`, `boot_button_test`, `potentiometer_test`,
`wav_header_test` and `cmu_menu_test`.

```sh
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -Wall -Wextra -Werror -I main "tests/$test_name.cpp" -o "/tmp/vox-external-$test_name"
"/tmp/vox-external-$test_name"
```

The clock test covers pulse division, tempo changes, rearming, YES/NO,
explicit confirmation and the timeout across timer wraparound. The panel
test also passed with its expected Voice release event restored.
The OLED character, topic selection and voice preset tests passed with the
same compile flags and the linked OLED code and, for topic selection, the
generated phrase tables and text implementation. The rhythm scheduler test
passed with the pinned TinyTTSTools checkout:

```sh
c++ -isystem "$SDK_CPP_HEADERS" -std=c++20 -I main -isystem "$TOOLS/src" tests/rhythm_scheduler_test.cpp main/audio/{rhythm_scheduler,duration_profile,phoneme_sequence,experiment_tools}.cpp -o /tmp/vox-external-rhythm_scheduler_test
/tmp/vox-external-rhythm_scheduler_test
```

With `VOX_CHARACTER_ASSET_DIR` set to the extracted Pico asset package,
`PYTHONDONTWRITEBYTECODE=1 python3.12 -m unittest discover -s tests -v`
passed 13 tests.

**Target** — With ESP-IDF v5.5.1-dirty active, both
`IDF_COMPONENT_MANAGER=0 ninja -C build/baseline` and
`IDF_COMPONENT_MANAGER=0 ninja -C build/ttstools` exited 0 for ESP32-S3.
Application images are 0x1de950 and 0x2010c0 bytes in the 3 MiB app partition.

**Device** — Built commit `cd8bbdd` and flashed the TinyTTSTools app from
`build/ttstools` with
`python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before usb_reset --after watchdog_reset write_flash --verify @flash_app_args`.
Esptool verified the flashed data. The USB startup log identified
version `cd8bbdd`, reported the SH1106 responding at `0x3c` with the first
frame sent, reported panel controls ready and showed one prepared Cyberpunk
phrase (19,264 PCM frames). The I²C driver emitted its existing pull-up warning.

**Pin swap trial** — The owner requested Clock In on GPIO 17 and Trigger In
on GPIO 16. The TinyTTSTools target build and app-only flash commands above
passed with the swapped board assignments. Esptool verified the flashed data.
USB logs confirm the first OLED frame, panel initialization and one prepared
Cyberpunk phrase (21,440 PCM frames). Image SHA-256:
`5d8aa57de37297db0dde8ab0e24676b3513baed162f4122b6931719a9089084e`. The owner confirmed both external inputs worked on the assembled prototype.

**Next action** — Use the panel and conditioned inputs to verify:

- Test the physical and external Trigger independently. Hold Trigger In
  HIGH and check for one request per rising edge. Test while playing,
  while a phrase is pending and with an empty prepared bank.
- Start in Internal and send a pulse to Clock In. Check the OLED and
  confirm that the metronome keeps its internal tempo until pressing YES.
  Repeat with NO and with a 15-second timeout. Keep the pulse train running
  after each dismissal, then pause for at least 2 seconds and restart it.
- Select External and compare metronome and BEAT/RHYTHM phrase onset with
  the incoming clock, using two pulses per quarter note. Change the
  external tempo and check newly prepared Formant/PSOLA phrases. Stop
  and restart the pulses, return to Internal through Source, and check
  the original menu and playback behavior.

## Desktop Voice Lab — host renders verified

This owner-approved voice-engine experiment runs independently of the
current firmware and hardware work. The lab exposes Formant, PSOLA,
PicoTTS, PhonemeVocoder and DiphoneVocoder in one browser. Ten named
Formant candidates are available for auditioning. See the [startup
command](../README.md#desktop-voice-lab) and [listening procedure and
render times](VOICE-ENGINE-EXPERIMENT.md#desktop-voice-lab).

**Host** — `bash tools/voice_lab/start.sh --build-only` compiled the native
renderer against the pinned dependencies. With `VOX_PICO_DIR` set to the
pinned checkout, `python3 tools/voice_lab/smoke.py build/voice-lab/render "$VOX_PICO_DIR/pico/lang"`
passed all five engine renders, exact 32,000-frame Rhythm output for
Formant and PSOLA, native control checks and fixed-pitch/duration timbre
comparisons. Headless macOS Chrome exercised playback state for all five
engines, same-phrase A/B, per-phone edits, exact JSON save/load and
import/export, Rhythm WAV export, Stop and debounced preview. The
`experiment_tools_test`, `experiment_stream_test`, `rhythm_scheduler_test`
and `wav_header_test` C++20 tests built and ran with Apple Clang and
`-O2 -Wall -Wextra -Werror`. `python3 -m unittest discover -s tests -v`
passed 12 tests and skipped the asset-dependent test suite.

**Compact Formant** — The browser opens Formant with six sliders and one
modifier selector. `node --check tools/voice_lab/lab.js` passed. A headless
Chrome check verified the control count, fixed/default values across random
draws, auto-preview, exact local save/load, a 32,000-frame Rhythm render
and preservation of custom settings when loading an Advanced preset.
A Node check verified that Compact saves breathiness at 0.047 across 30
random draws, Advanced retains its native default, and the native CLI
renders Formant with the fixed value. The change is browser-side.

A targeted Node check of the Compact randomizer passed for both linked and
independent resonance draws and preserved Pitch and speedScale. A follow-up
check verified that Randomize resets Modifier to None in Free and Rhythm
while manual modifier selection remains available. `node --check tools/voice_lab/lab.js`
also passed.

A Node check verified a 120 Hz default for Compact Formant on startup and
reset, along with preservation of explicit preset pitch values.

**F1 gain experiment** — The macOS build applies the local normalization
patch below `mouthScale = 1`. See [instrumented results](VOICE-ENGINE-EXPERIMENT.md#render-path-and-assets).
`bash tools/voice_lab/start.sh --build-only` and the native five-engine smoke
check passed. Diagnostic PCM at 135 Hz matched the pinned original at
scales 1.0 and 1.3 and differed at 0.50 and 0.65. This build used the desktop
patch. Device and listening checks remain open.

**Low-scale peak control** — The desktop F1 patch now scales each low-F1
phoneme before PCM conversion and limits the final gain from the measured
peak. The five-engine native smoke check passed after
`bash tools/voice_lab/start.sh --build-only`. An 81-render matrix across
three phrases, pitches, low mouthScale values and spectral tilts returned
no full-scale PCM samples. PCM at 1.0 and 1.3 matched the original pin.
The live server returned the rebuilt renderer's WAV. Audible evaluation
remains open.

**Zero-overlap joins** — A diagnostic renderer using the pinned G2P counted
the absolute PCM step at every Formant phoneme join across three phrases and
mouth scales 0.50, 0.65 and 1.0 at 120 Hz. Before the edge taper, the worst
step across those cases was 1,465 PCM units. After the taper, every measured
join step was zero and all phoneme frame offsets were unchanged.
`bash tools/voice_lab/start.sh --build-only` and the native five-engine smoke
check passed. The live server returned the rebuilt renderer's WAV.

**Peak control across mouth scales** — At 1.14 and 120 Hz, the previous
instrumented path folded 499 float samples and clipped 17 at final gain
for “The water remembers everything.” The desktop peak control now applies
throughout the range. `bash tools/voice_lab/start.sh --build-only` and the
five-engine smoke test passed, including a six-scale PCM ceiling regression.
The live server's 1.14 render matched the rebuilt CLI.

**Panel candidates** — Seven Compact Formant voices are available in the
[proposed knob order](VOICE-ENGINE-EXPERIMENT.md#seven-panel-candidates).
A Node check verified that selecting each candidate preserves the current
Pitch and speedScale. All seven rendered at 120 Hz in Free and Rhythm,
with zero full-scale PCM samples and 32,000 frames per Rhythm render.
The owner removed Hollow after listening and placed Glass before Thin.

**Phrase editor** — The lab builds the four firmware phrase packs and
offers their procedural generator beside the editor. `bash tools/voice_lab/start.sh --build-only`,
the five-engine smoke test and the four Python phrase-pack tests passed.
Loopback checks generated and rendered each topic in Formant Free and
Rhythm, PSOLA Rhythm and Pico Free. Chrome verified that Generate fills the
editor and Auto-preview plays the generated phrase.

**Target** — ESP-IDF v5.5.1 built the existing Pico/Formant/PSOLA profile,
producing a 2,101,584-byte app, using the pinned Pico component checkout
and TinyTTSTools:

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/voice-lab-target \
  -D "SDKCONFIG=$PWD/build/voice-lab-target/sdkconfig" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" build
```

### Formant panel mapping

The owner selected Pitch, Voicing and Preset in that physical order. The
right pot selects one of seven preset zones from its calibrated travel.
The FIFO selection includes the preset ID; movements within the same zone
leave that selection and its prepared work eligible. Crossing a zone
revises the selection. See the [mapping and thresholds](FORMANT-CONTROLS.md).

**Host** — Apple Clang C++20 with `-Wall -Wextra -Werror` built and ran
`formant_preset_test`, `voice_preset_selection_test`,
`experiment_tools_test`, `experiment_stream_test` and
`rhythm_scheduler_test`. The Formant preset test covers both sides of
each zone, hysteresis, in-zone publication, requeueing text on a change and
rejecting stale in-flight PCM. The native Voice Lab build and five-engine
smoke test passed using the shared catalog.

**Target** — The ESP32-S3 build command above passed with ESP-IDF v5.5.1
and produced a 2,108,512-byte app.

**Device** — esptool v4.14.0 wrote the bootloader, application and
partition table with `esptool --chip esp32s3 -p <USB-port> -b 460800
--before default_reset --after hard_reset write_flash @flash_args`. All
three hashes verified and esptool requested a hard reset. Runtime potentiometer diagnostics were observed over USB after reset.
Physical knob direction, boundary behavior and listening still need
verification on the panel.


### Diphone ESP32-S3 experiment

The owner selected the opt-in board experiment after trying Diphone in
the desktop lab. See the [build profile, controls and measurements](VOICE-ENGINE-EXPERIMENT.md#diphone-on-esp32-s3).

**Host** — `bash tools/voice_lab/start.sh --build-only` and the five-engine
smoke test passed. Ten Mac runs per settings matched the pinned decoder's
WAV byte-for-byte across the four tested settings. The native reference
median fell from 31.84 to 1.11 ms. The C++20 OLED/Voice test passed with
both the three- and four-engine cycle.

**Target** — The documented ESP-IDF v5.5.1 build passed with a
3,166,320-byte app. The 3 MiB app size guard rejected the initial build
by 20,592 bytes. The existing large-app experiment table keeps the previous
data partition and application offsets.

**Device** — esptool v4.14.0 wrote and verified the bootloader, application
and partition table on the connected ESP32-S3. USB diagnostics reported
all six startup benchmark runs. The median render-only time was 601.52 ms
and the run using the phrase producer's cooperative yields was 1,063.99 ms
for 3.208 seconds of audio. The normal Pico queue also resumed preparation.
Panel audition and manual Diphone control checks remain open.

**Desktop decoder A/B** — Voice Lab exposes a desktop Original entry that
uses the pinned sample-at-a-time path. Both entries share the same controls
and whole-sequence vocoder. The native smoke check covers four comparisons.
A 36-case CLI matrix matched the cached, Original and previous pre-cache
WAVs byte-for-byte, and the live HTTP comparison matched at resampling 98,
speed 1 and Auto unit duration. The alternate decoder selector is host-only.

**Desktop Diphone v1** — The v1 entry replaces Original in the lab.
`bash tools/voice_lab/start.sh --build-only` and the native smoke test
passed. The smoke checks both “is” and the baseline phrase with crossfade
enabled and disabled. Twelve additional standard/v1 pairs ran with
Native or 98 resampling and 4 or 30 ms crossfade. The live API matched
the saved WAVs for “is”. At Native and 30 ms crossfade, the standard word
render lasted 286 ms and v1 lasted 318 ms. Listening remains open.
The firmware Diphone renderer keeps the standard joins.

**Desktop Diphone vowel onset** — The owner heard no clear improvement
from v1 joins on “is.” Inspection of the matching ADPCM unit exposed excess
leading silence in SIL_IH. A v1-only prefix correction moved the measured
onset from 80 to 50 ms, but the owner heard a sharper artifact. The prefix
correction was reverted and the original v1 join experiment remains available.

After reverting, the macOS build and five-engine smoke test passed.
Eight CLI renders of “is” and the live v1 reference WAV matched the
pre-trim renderer byte-for-byte.

## Desktop Voice Lab DSP — host verified, listening open

The approved desktop experiment adds eSpeak NG and independent voclib,
Codec2 and Soundpipe LPC processing. SAM remains blocked by the named
port's licensing status. See the [experiment guide](VOICE-ENGINE-EXPERIMENT.md#speech-post-processing)
for versions, licenses and target port considerations.

**Host** — `bash tools/voice_lab/start.sh --build-only` passed on Intel
macOS. The existing `python3 -B tools/voice_lab/smoke.py build/voice-lab/render build/voice-lab/esp-picotts/pico/lang`
passed. All six existing native entries produced identical WAVs for
“The moon is blue.” compared with the pre-trim renderer. With the server
running, `python3 -B tools/voice_lab/smoke_dsp.py http://127.0.0.1:18766`
verified all 21 source/effect pairs in Free mode, Formant and PSOLA in
Rhythm, all seven Codec2 modes, voclib shift boundaries and LPC frame-size
bounds. Paired dry WAVs matched Bypass byte-for-byte. Wet PCM matched the
dry frame count and stayed below full scale. Default processing on the
test phrase took 434–740 ms for voclib, 338–391 ms for Codec2 and
339–560 ms for LPC, including sample-rate conversion. Headless Chrome
verified engine switching, DSP reset, dry playback, A capture and JSON
export/import. Listening for intelligibility and characteristic artifacts
remains open.

**Target and device, voclib Noise benchmark** — The owner approved a
temporary ESP32-S3 benchmark. A standalone ESP-IDF build flashed and ran
with the same 32-band, six-filter Noise settings as the desktop test.
For 3.050 s of prepared PCM, median voclib time on one 160 MHz core was
7.157 s. The separate internal-RAM block path took 7.125 s in the
kernel. See the [benchmark details](VOICE-ENGINE-EXPERIMENT.md#voclib-noise-timing-on-esp32-s3).
The previous app was restored and esptool verified the application and
partition table against the saved images. Full-pipeline latency and
device listening remain open.

### Seven additional desktop effects — host verified, listening open

Granular synthesis, Frequency Shifter, Wavefolding, Feedback Delay,
Amplitude Modulation, Sample & Hold and Phase Distortion are available in
the DSP selector. See the [experiment guide](VOICE-ENGINE-EXPERIMENT.md#speech-post-processing)
for controls and render behavior.

**Host** — `bash tools/voice_lab/start.sh --build-only` and
`python3 -B tools/voice_lab/smoke.py build/voice-lab/render build/voice-lab/esp-picotts/pico/lang`
passed. `python3 -Bu tools/voice_lab/smoke_dsp.py http://127.0.0.1:18766`
verified all 70 engine/effect pairs in Free mode, the seven new effects
with Formant and PSOLA in Rhythm, paired Dry/Wet, upper control bounds,
deterministic granular output and byte-identical zero mix. The new
effects took 33–78 ms of server-side DSP time on Intel macOS for
“The moon is blue.” across the seven engines. A tone and impulse check
verified signed frequency shift and feedback tap timing. Headless Chrome
verified the selector, a Frequency Shifter preset with an edited value,
reset, rendering, dry playback, A capture and JSON export/import.

**Target and device** — Desktop experiment. No target build or device
measurement for these effects. Next action is to audition them and
select candidates for an ESP32-S3 timing experiment.

### DaisySP desktop effects — host verified, listening open

The existing DSP selector includes eight DaisySP processors, including
ReverbSC from DaisySP-LGPL. The
[experiment guide](VOICE-ENGINE-EXPERIMENT.md#speech-post-processing)
records the controls, pinned sources and overlap with earlier effects.

**Host** — `bash tools/voice_lab/start.sh --build-only`,
`python3 -B tools/voice_lab/smoke.py build/voice-lab/render build/voice-lab/esp-picotts/pico/lang`
and `python3 -Bu tools/voice_lab/smoke_dsp.py http://127.0.0.1:18766`
passed on Intel macOS. The HTTP test covered 56 DaisySP engine/effect pairs
in Free mode, and all eight effects with Formant and PSOLA in Rhythm.
It checked control range endpoints, zero mix, paired dry PCM, frame counts
and output headroom. DSP time for “The moon is blue.” across the seven
engines was 32–56 ms at defaults. In headless Chrome the DaisySP selector,
Pitch Shifter preset save/load and reset, and Dry/Wet playback passed.

**Target and device** — Desktop implementation. Next action is listening
in the Lab to choose effects for any later ESP32-S3 measurements.

### Desktop DSP chain — host verified

Voice Lab renders effects in list order and saves them in the version 1
preset. Each stage can be added, edited, reset or removed individually.
See the [experiment guide](VOICE-ENGINE-EXPERIMENT.md#speech-post-processing).

**Host** — `node --check tools/voice_lab/lab.js` and
`python3 -Bu tools/voice_lab/smoke_dsp.py http://127.0.0.1:18766`
passed. HTTP checks covered stage order, repeated effects, bypass,
legacy single-effect requests, invalid stages and paired original dry
audio. Disabled stages produce the same result as skipping them, and
an entirely disabled chain returns the original WAV. Headless Chrome
verified adding repeated effects, canceling and confirming removal,
playback, save/load and legacy JSON import. It also confirmed that
turning a stage off preserves its parameters and that the saved preset
restores the disabled state.

**Target and device** — Desktop implementation. Next action is to audition
chains in Voice Lab.

### Firmware Flanger → Chorus preset — flashed and rendered on ESP32-S3

The right knob selects presets for all enabled voices. Formant adds an
eighth zone for Neutral with effects. Pico, PSOLA, Diphone and optional
CMU use Original and FLG+CHORUS. See [panel controls](FORMANT-CONTROLS.md)
and [DSP defaults](VOICE-ENGINE-EXPERIMENT.md#firmware-flanger--chorus-preset).

**Host** — Apple Clang C++20 with `-Wall -Wextra -Werror` built and ran
`formant_preset_test`, `voice_preset_selection_test` (standard and
Diphone profiles), `topic_selection_test`, `potentiometer_test` and
`panel_controls_test`. The firmware DSP compiled on the Mac with
allocation and scheduler stubs. Twice rendering the same 37,120-frame
Pico fixture gave identical PCM. Against the desktop chain on that same
fixture the maximum difference was one PCM16 LSB.

**Target** — ESP-IDF 5.5.1 built a 3,168,896-byte application with
the 12 MiB factory partition. Build command with the pinned checkouts:

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/panel-fx-target \
  -D "SDKCONFIG=$PWD/build/panel-fx-target/sdkconfig" \
  -D "SDKCONFIG_DEFAULTS=$PWD/sdkconfig.defaults;$PWD/main/experiments/sdkconfig.cmu" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D VOX_DIPHONE=ON \
  -D "FETCHCONTENT_SOURCE_DIR_VOX_DAISYSP=$DAISYSP" build
```

**Device** — Esptool v4.14.0 verified the existing partition table at
0x8000, wrote the application at 0x10000 using `write_flash @app-flash_args`,
and confirmed its digest with `verify_flash 0x10000 vox-01.bin`. On boot,
the right pot selected FLG+CHORUS for Pico. The device prepared 15,424
and 19,264 frames with 160.156 and 201.592 ms of DSP time, including
cooperative yields. Listening on the DAC and exercising the new presets
on the other engines remain open.

## PicoTTS latency experiments

Fixed dry phrase “The moon is blue.” with US English PicoTTS, Pitch/Rate/Gain
100%, on the same ESP32-S3. The benchmark uses the firmware synthesis adapter
and the serial WAV exporter. Timings exclude engine initialization, effects,
playback and USB transfer. The two baseline boots supply ten warm samples.
Each other profile supplies five warm samples. The table shows medians.
Synthesis is measured from the first text byte handled by Pico to the final
PCM callback and includes the adapter's cooperative scheduler yields.

| Firmware | Warm runs | Queue (ms) | Synthesis (ms) | Tail (ms) | Total (ms) | Δ total | WAV matches |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original, -Og, 160 MHz | 10 | 49.901 | 1417.774 | 392.230 | 1859.932 | +0.0% | 6/6 |
| Queue notifications, -Og, 160 MHz | 5 | 0.082 | 1430.442 | 1.527 | 1432.077 | -23.0% | 6/6 |
| Pico core -O2, 160 MHz | 5 | 49.918 | 1522.876 | 397.121 | 1969.945 | +5.9% | 6/6 |
| Pico core -O2, 240 MHz | 5 | 29.920 | 1367.781 | 392.216 | 1789.941 | -3.8% | 6/6 |
| Original core, -Og, 240 MHz | 5 | 49.903 | 1200.646 | 399.358 | 1649.929 | -11.3% | 6/6 |
| Queue notifications, -Og, 240 MHz | 5 | 0.062 | 1233.277 | 1.483 | 1234.841 | -33.6% | 6/6 |

Queue notifications saved 428 ms end to end. At 160 MHz, core `-O2`
increased synthesis time by 105 ms. Raising the frequency to 240 MHz with
the original compiler flags reduced synthesis time by 217 ms and total
render time by 210 ms.

Together, queue notifications and 240 MHz saved 625 ms against the original
profile, 197 ms against notifications alone, and 415 ms against frequency
alone. The combined profile kept the core, wrapper and app at `-Og`. Esptool
confirmed the existing app before the test and verified restoration
afterward.

**Device** — Esptool v4.14.0 verified each app-only write at `0x10000`.
The USB boot log confirmed the CPU frequency. Both baseline boots and
each experiment matched the complete original WAV at all six corresponding
run indices. Each file contains 15,680 mono PCM16 frames at 16 kHz.
Different run indices produced distinct WAVs even in the original build.
Esptool verified the restored application after the measurements.

**Host** — `PYTHONDONTWRITEBYTECODE=1 python3.12 -m unittest discover -s tests -v`
passed 12 tests. The viseme asset suite skipped because the optional asset
directory was unavailable. Both Pico dependency patches passed
`git apply --check --whitespace=error` against the pinned checkout.

**Target** — ESP-IDF 5.5.1 built every profile with the
[benchmark build command](../README.md#benchmark-picotts-on-esp32-s3).
The builds used separate SDK configurations and the embedded Pico US voice.
The `-O2` builds initialize a local byte in Pico's file parser to address a
GCC `-Werror=maybe-uninitialized` diagnostic. Compile commands showed `-O2`
after `-Og` for the Pico core and `-Og` for the FreeRTOS wrapper and app.

### Full panel firmware with Pico latency changes

**Host** — `PYTHONDONTWRITEBYTECODE=1 python3.12 -m unittest discover -s tests -v`
passed 12 tests. The viseme asset suite skipped because the optional asset
directory was unavailable.

**Target** — The [full panel build command](../README.md#build-the-full-panel-firmware-with-faster-picotts)
passed with ESP-IDF 5.5.1 and produced a 3,149,936-byte ESP32-S3 app. The
compile database includes the production entry point, DAC playback, phrase
bank and Diphone adapter. The patched Pico core and wrapper compile at
`-Og` and the target configuration sets the CPU to 240 MHz.

**Device** — Esptool v4.14.0 verified the app-only write at `0x10000`.
The USB log confirmed 240 MHz, USB WAV export initialization, an OLED
response at `0x3c` with the first frame sent and MVP1 panel controls ready.
The full phrase bank prepared two Cyberpunk phrases with Pico and
FLG+CHORUS in 2,448 and 2,457 ms. These are whole phrase preparation
measurements for generated texts. The accelerated panel image remained
installed.

**Next action** — Verify physical Trigger and analog DAC playback on
the assembled panel.

## Future milestones

These are proposed scopes. Each needs explicit approval to become active.
Desktop sound and hardware work can run independently when approved.

| Milestone | Scope | Acceptance |
| --- | --- | --- |
| M1 — Desktop sound | Template generator, local TTS, software vocoder, WAV preview | Render and listen to all three directions. Save dry and wet audio and test deterministic fixtures. |
| M2 — Integrated preview | Desktop/device text and state exchange, BOOT-triggered desktop playback | Demonstrate without the DAC that the displayed phrase and heard phrase match. |
| M3 — Remaining embedded playback | WAV upload and playback timing measurements | Play uploaded WAV on local trigger. Measure onset latency, retriggers and underruns. |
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
