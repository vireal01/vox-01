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
    G["Procedural topic packs"] --> T["Offline speech synthesis"]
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
offline PicoTTS, a two-entry prepared-phrase FIFO and procedural text generation. The soldered MVP1 panel adds Trigger, Repeat,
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

## Desktop Voice Lab

On macOS, with Xcode Command Line Tools, Git, Python 3 and Homebrew installed:

```sh
brew install espeak-ng ffmpeg && bash tools/voice_lab/start.sh
```

Open the loopback URL printed by the server, normally
`http://127.0.0.1:8765`. The first run downloads the pinned engines and
resources into the ignored build directory. Codec2 is built from its pin. If
CMake is missing, the script installs it in a build-local Python environment.
See the [Voice Lab controls and
listening procedure](docs/VOICE-ENGINE-EXPERIMENT.md#desktop-voice-lab).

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
the most recent playback for the active topic and renderer.

```sh
python scripts/fetch_wav.py --wait /dev/cu.YOUR_BOARD_PORT phrase.wav
```

## Benchmark PicoTTS on ESP32-S3

The opt-in benchmark synthesizes “The moon is blue.” with the embedded US
English voice and Pitch, Rate and Gain at 100%. It exports the dry mono
16 kHz PCM and measures the time from request submission to buffer
readiness, excluding engine initialization and USB transfer.

In an activated ESP-IDF 5.5.1 shell, set `PICO_CHECKOUT` to a separate
checkout of the commit pinned in [the component manifest](main/idf_component.yml).
Use a fresh build directory per profile.

```sh
BUILD=build/pico-benchmark
DEFAULTS="$PWD/sdkconfig.defaults;$PWD/main/experiments/sdkconfig.pico-benchmark;$PWD/main/experiments/sdkconfig.cmu"
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "$BUILD" \
  -D "SDKCONFIG=$PWD/$BUILD/sdkconfig" -D "SDKCONFIG_DEFAULTS=$DEFAULTS" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D VOX_PICO_BENCHMARK=ON build
```

With the 12 MiB factory partition already installed, flash the app and
record six requests after the board resets. Use an unused output directory.

```sh
(cd "$BUILD" && python -m esptool --chip esp32s3 -p "$PORT" -b 460800 \
  --before usb_reset --after watchdog_reset write_flash --verify @flash_app_args)
python -B scripts/bench_pico.py "$PORT" "$BUILD/capture"
```

Run 0 initializes Pico. Warm timing uses runs 1–5. Compare complete WAV
files from the same run index after each reset. Pico preserves synthesis
state across successive renders, so different indices can produce
different PCM even with the same settings. In `timing.csv`, add
`first_pcm_us` and `pcm_span_us` for the interval from Pico receiving text
to the final PCM callback.

For the queue experiment, apply
`git -C "$PICO_CHECKOUT" apply "$PWD/main/experiments/picotts-notify.patch"`
to a separate pinned checkout before building. For the combined queue
and 240 MHz profile, append
`;$PWD/main/experiments/sdkconfig.pico-240` to `DEFAULTS`.
Use the clean dependency for the original benchmark. See the [device
results](docs/PLAN.md#picotts-latency-experiments).

## Build the full panel firmware with faster PicoTTS

Apply the Pico notification patch to the pinned `PICO_CHECKOUT` as shown
above. Set `TOOLS` and `DAISYSP` to the pinned checkouts in the
[voice engine guide](docs/VOICE-ENGINE-EXPERIMENT.md). The build uses the
panel application with the Pico, Formant, PSOLA and Diphone voices and
the USB serial console.

```sh
BUILD=build/panel-pico-240
DEFAULTS="$PWD/sdkconfig.defaults;$PWD/main/experiments/sdkconfig.cmu;$PWD/main/experiments/sdkconfig.voice-presets;$PWD/main/experiments/sdkconfig.pico-240"
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B "$BUILD" \
  -D "SDKCONFIG=$PWD/$BUILD/sdkconfig" -D "SDKCONFIG_DEFAULTS=$DEFAULTS" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D VOX_DIPHONE=ON \
  -D "FETCHCONTENT_SOURCE_DIR_VOX_DAISYSP=$DAISYSP" build
```

With the 12 MiB factory partition installed, use the app-only flash
command above. Startup should report 240 MHz, send the first OLED frame,
initialize the panel controls and prepare two Pico phrases.

## Select a topic and play through PCM5102A

Use the DAC jack with your line input. Rotate the EC11 to move between
Voice, Topic and Direction. With Topic highlighted, tap the encoder to
open the topic grid. Turn to select Cyberpunk, AI, Glitch or Space. Tap to
confirm or hold for one second to cancel. Direction displays Memory.

The Voice button cycles the renderer in this order: **Pico → Formant →
PSOLA → Pico**. The main menu's Voice row shows the active renderer; tap on
that row does not open a submenu. The right pot chooses presets and the
OLED shows the three controls when a pot moves. See the
[panel mapping](docs/FORMANT-CONTROLS.md).

## Edit procedural text packs

The firmware generates short English phrases locally from four topic packs.
Cyberpunk is the default. The producer selects a bank line or fills a grammar
template before synthesizing PCM. Repeat replays the last selected phrase.
Edit the JSON under `assets/text/` and rebuild. The build validates the packs
and compiles them to C++ tables in its build directory.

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
40–240 BPM for Internal; press to return. The first rising edge on Clock In
asks **Switch to external clock?** Turn the encoder to choose and press to
confirm. YES is highlighted initially. NO and the 15-second timeout keep
the internal clock running. After either dismissal, a continued pulse train
keeps the dialog closed. See the [clock architecture](docs/ARCHITECTURE.md#clock-and-metronome)
for the inactivity interval and pulse resolution.

Use Clock → Source to select Internal or External manually, then press to
confirm. Trigger In behaves like the physical Trigger button in all Sync
modes. Sync defaults to FREE (immediate playback).
BEAT starts ordinary speech on the next beat.
Select Metronome to toggle it on or off and set its volume. Hold the encoder
to go back. The metronome is off by default and settings reset on reboot.
When enabled, its click is mixed into the same output as speech across menus.
The implementation still needs device listening and timing validation.

For timed words and syllables, use a firmware build with TinyTTSTools
and cycle Voice to Formant or PSOLA. In Clock, select **RHYTHM** under Sync,
then choose Length (1, 2, 4 or 8 beats), Grid (1/4, 1/8 or 1/16), and Pattern
(Whole, Words, Syllables or Sparse). The next Trigger or Repeat starts
prepared audio on a quarter-note beat. A setting change cancels pending
playback and prepares new audio. The menu shows **UNSUPPORTED** for
incompatible voices and **NO FIT** when preparation cannot meet the budget.
See [RHYTHM patterns](docs/ARCHITECTURE.md#rhythm-patterns) for group timing
and rests in each pattern.
