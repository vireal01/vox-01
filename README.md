# VOX-01

VOX-01 is a standalone generative speech instrument **designed for Eurorack**.
The idea is to turn short, evocative phrases into playable musical material,
with local text generation, speech synthesis, and eventually vocoder processing.

In the intended workflow, the musician chooses a topic and a direction
(Sensation, Memory, or Question), previews the next phrase on the OLED, and
triggers its playback. A prepared-phrase queue
keeps generation and synthesis off the trigger-to-sound path. The planned
panel provides live Speed, Tone and Volume, Repeat and Voice controls, a menu
encoder, clock/trigger/CV inputs, and an End of Phrase output.

## Panel concept

<table>
  <tr>
    <td align="center"><img src="docs/images/vox-01-panel-concept.jpg" width="300" alt="VOX-01 black Eurorack front-panel concept render with OLED, knobs, encoder, buttons and jacks"></td>
    <td align="center"><img src="docs/images/vox-01-panel-layout.svg" width="300" alt="Proportional 14 HP faceplate sketch with 34.4 by 24 mm OLED aperture"></td>
  </tr>
  <tr>
    <td align="center">Concept render</td>
    <td align="center">Preliminary dimensional layout</td>
  </tr>
</table>

Proposed **14 HP / 3U** front panel: 70.8 × 128.5 mm, with a
**34.4 × 24 mm** OLED aperture. The images show the intended panel, not a
photograph of assembled hardware or a fabrication drawing. Actual component
mounting dimensions, PCB clearances, and electrical interfaces remain to be
verified. DEV-01 is a USB-powered, solderable prototype; unimplemented
Eurorack jacks must remain disconnected.

## How it works

```mermaid
flowchart TD
    G["Topic phrases: built-in or local TinyStories"] --> T["PicoTTS: offline speech synthesis"]
    T --> Q["Prepared phrase FIFO: text + PCM in PSRAM"]
    Q --> O["SH1106 OLED: menu and readiness"]
    Q --> P["Playback"]
    B["Trigger / BOOT / Repeat"] --> P
    P --> I["I2S / PCM5102A"]
    I --> A["Analog line out"]
    M["EC11 topic selection"] --> G
    C["Planned: clock and protected CV"] -.-> P
    D["Planned: Speed, Tone and vocoder DSP"] -.-> P
    P -.-> E["Planned: End of Phrase output"]
```

**Working prototype:** ESP32-S3 (N16R8), SH1106 OLED, PCM5102A line playback,
offline PicoTTS, a two-entry prepared-phrase FIFO and an optional TinyStories
text-generation experiment. The soldered MVP1 panel adds Trigger, Repeat,
Voice, an EC11 encoder, and Speed, Chaos and Tone potentiometers. The OLED shows
topic selection and phrase readiness. The controls and ADC readings also
appear in the USB log. Conditioned Eurorack I/O, vocoder processing and
rack power are planned.

- [Product concept](docs/CONCEPT.md) · [Architecture](docs/ARCHITECTURE.md)
- [MVP1 wiring map](docs/MVP1-WIRING.md) · [Panel and controls](docs/PANEL-CONTROLS.md) · [BOM](hardware/BOM/README.md) · [KiCad wiring design](hardware/KiCad/README.md)
- [Implementation plan and verification](docs/PLAN.md) · [Contribution guidance](AGENTS.md)

## Set up ESP-IDF

Use **ESP-IDF v5.5.1** with the ESP32-S3 toolchain. On macOS, install Apple
Command Line Tools with `xcode-select --install` if needed. Install
Python 3.9 or newer, CMake and Ninja if missing. The Espressif guide lists Homebrew,
MacPorts and Linux prerequisites.
[ESP-IDF v5.5.1 setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/get-started/linux-macos-setup.html)

```sh
mkdir -p ~/esp
git clone --branch v5.5.1 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v5.5.1
(cd ~/esp/esp-idf-v5.5.1 && ./install.sh esp32s3)
```

## Configure and build

From the VOX-01 directory, run `git init -b main` once if it has no Git
metadata. Activate the SDK in each build shell and confirm the version.

```sh
. ~/esp/esp-idf-v5.5.1/export.sh
idf.py --version
```

Set the target on first setup, then build. For subsequent builds run
`idf.py build`.

```sh
idf.py set-target esp32s3
idf.py build
```

An existing `sdkconfig` takes precedence over `sdkconfig.defaults`.
For a checkout with an existing config, set `CONFIG_ESP_MAIN_TASK_STACK_SIZE=6144`
to leave stack space for OLED updates and WAV export.
Back up any local settings before rerunning `set-target` to regenerate the
configuration. Inspect the current build and device results in
[PLAN.md](docs/PLAN.md#m0-hardware-bring-up--complete).

## Wire, flash and monitor

Check the [bring-up pin assignments](docs/ARCHITECTURE.md#bring-up-pin-assignments)
before connecting the OLED. Connect the ESP32-S3 with a USB data cable.
On macOS, use `ls /dev/cu.*` to identify the port that appeared. It can
belong to native USB Serial/JTAG or a USB-to-UART bridge. UART0 logs use
115200 baud. Replace the port below and exit the monitor with **Ctrl+]**.
[Espressif build, flash and monitor guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/get-started/linux-macos-setup.html#build-the-project)

```sh
idf.py -p /dev/cu.YOUR_BOARD_PORT flash monitor
```

Leave BOOT released for a normal reset. If automatic flashing fails, hold
BOOT, tap EN/RESET, release BOOT, then retry flashing.

## Render a phrase and retrieve the WAV

If you are upgrading an M0 checkout, back up `sdkconfig` and rerun
`idf.py set-target esp32s3` before building. The TTS firmware uses a 3 MiB
factory partition and enables heap allocations in PSRAM. Flash the entire
image so the bootloader, partition table and app are updated together.
The first managed build fetches the PicoTTS dependency pinned in
[`main/idf_component.yml`](main/idf_component.yml).
[PicoTTS source and voice notice](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/pico/lib/NOTICE)

1. Wait until the OLED shows at least `1 PHRASE READY`. Press Trigger
   or BOOT to play the oldest ready phrase through the
   [PCM5102A](components/pcm5102a.md#vox-01-wiring). Both a tap and a hold
   on BOOT request one playback.
2. Close the serial monitor with **Ctrl+]** to free the port. Leave the
   board powered and keep the topic selected so the last played phrase
   remains in PSRAM.
3. In the activated ESP-IDF shell, download to a new file and open it on macOS.

```sh
python scripts/fetch_wav.py /dev/cu.YOUR_BOARD_PORT phrase.wav
open phrase.wav
```

The Python helper uses pyserial, which is available in the ESP-IDF
environment. For a port that resets when opened, start the utility with
`--wait` and press BOOT after a phrase becomes ready. The WAV contains
the most recent playback for the active topic and voice preset.

```sh
python scripts/fetch_wav.py --wait /dev/cu.YOUR_BOARD_PORT phrase.wav
```

## Select a topic and play through PCM5102A

Use the DAC jack with your line input. Rotate the EC11 to move between
Voice, Topic and Direction. With Topic highlighted, tap the encoder to
open the topic grid. Turn through the 16 topics in row order, from Water
to Void. Passing the middle switches pages in either direction. Tap to
confirm or hold for one second to cancel. Direction displays Memory.

The optional [CMU SLT experiment](docs/VOICE-ENGINE-EXPERIMENT.md#cmu-slt-firmware-experiment)
adds an Engine selector under Voice. The default firmware retains its Pico
preset menu; the CMU build uses a larger application partition.

### Select a voice preset

Tap **Voice**, then tap **Preset**. The Voice submenu shows the Pico
voice model separately from the active preset. In the selector, turn
right for the next preset or left for the previous one. The list wraps
between Normal and Alien. The OLED shows the highlighted preset's pitch
and rate on a 0–200% scale. Tap to apply or hold for one second to cancel.
Holding in the Voice submenu returns to the main menu. Normal is selected
at boot. The [evaluation report](sample/README.md#controls) lists the eight
configurations.

Confirming a new preset prepares the queued texts again with the new
settings. Changing topic prepares texts for the new topic. In both cases,
ongoing playback finishes, and Trigger or BOOT can play a new phrase as
soon as it is ready. Repeat becomes available after the first playback
under the new selection. If the screen shows `GENERATING`, wait for a ready
phrase. Play requests during playback or a WAV download are ignored.

## Try offline text generation

The optional ESP32-S3 build runs TinyStories 260K locally. Each phrase
starts with a prompt for the selected topic. The regular build uses three
short English lines per topic. Those lines also serve as a fallback in
the TinyStories build. The serial log reports each prepared phrase and the
model's setup time, inference time, throughput and free heap.

From the activated ESP-IDF environment, download the pinned assets into the
ignored build directory. CMake verifies both hashes when configured.

```sh
mkdir -p build/llm-assets
MODEL_URL=https://huggingface.co/karpathy/tinyllamas/resolve/0bd21da7698eaf29a0d7de3992de8a46ef624add/stories260K
curl -fL "$MODEL_URL/stories260K.bin" -o build/llm-assets/stories260K.bin
curl -fL "$MODEL_URL/tok512.bin" -o build/llm-assets/tok512.bin
idf.py -B build/llm -D VOX_LLM_ASSETS="$PWD/build/llm-assets" build
idf.py -B build/llm -p /dev/cu.YOUR_BOARD_PORT flash monitor
```

The optional host test uses those same files. The regular build uses the
built-in phrases. If reusing a CMake build directory configured for the
experiment, set `-D VOX_LLM_ASSETS=` to clear the cached setting.

```sh
mkdir -p build/host
c++ -std=c++20 -O3 -Wall -Wextra -Werror -I main \
  tests/tinystories_test.cpp main/text/tinystories.cpp main/text/text_generator.cpp \
  -o build/host/tinystories_test
build/host/tinystories_test build/llm-assets/stories260K.bin build/llm-assets/tok512.bin
```

## Run the bring-up checks

1. Save the startup log. Look for an ESP32-S3 with two cores, flash and
   PSRAM matching the [module capacity](docs/ARCHITECTURE.md#hardware-baseline),
   and nonzero available internal and PSRAM heap. If PSRAM initialization
   fails, check the module marking and octal settings in `sdkconfig`.
2. Verify the OLED shows `VOX-01` and a readable menu. Check orientation and
   the selection highlight. If blank, read the probe error in the serial log,
   check the wiring and address, and reset after fixing it.
3. Wait for a ready phrase, then press BOOT and compare playback with the
   phrase text in the USB log. Check that the ready count refills. For panel
   controls and topic changes, follow the [MVP1 checks](docs/MVP1-WIRING.md#проверка-органов-управления).

Record observed results in [PLAN.md](docs/PLAN.md). The instructions follow
the pinned ESP-IDF guide and the project's configuration. A successful local
target build or hardware run requires the evidence recorded there.

## Clock and metronome

In the main menu choose Clock. Select BPM and turn the encoder to adjust
40–240 BPM; press to return. Source offers Internal and External*, which
currently uses the internal clock. Sync selects FREE (immediate playback) or
BEAT (start on the next beat); Length* remains a placeholder.
Select Metronome to toggle it on or off and set its volume. Hold the encoder
to go back. The metronome is off by default and settings reset on reboot.
When enabled, its click is mixed into the same output as speech across menus.
The implementation still needs device listening and timing validation.
