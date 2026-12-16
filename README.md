# VOX-01

VOX-01 is a Eurorack speech synthesis and vocoder project. Start with
[AGENTS.md](AGENTS.md) for contribution guidance or
[PLAN.md](docs/PLAN.md) for current scope and verification status.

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

1. While the app is running, tap BOOT to select a phrase and hold BOOT for
   about one second to render the selected phrase. Release BOOT and wait
   for `WAV READY` on the OLED or the ready message in the monitor.
2. Close the serial monitor with **Ctrl+]** to free the port. Leave the
   board powered and running so the recording remains in PSRAM.
3. In the activated ESP-IDF shell, download to a new file and open it on macOS.

```sh
python scripts/fetch_wav.py /dev/cu.YOUR_BOARD_PORT phrase.wav
open phrase.wav
```

The Python helper uses pyserial, which is available in the ESP-IDF
environment. The saved file contains the board's dry speech. If opening the
port clears the recording or you want to open the port before rendering,
start the utility with `--wait` and hold BOOT once it reports that the port
is open.

```sh
python scripts/fetch_wav.py --wait /dev/cu.YOUR_BOARD_PORT phrase.wav
```

## Play the rendered phrase through PCM5102A

Connect the DAC to the [reserved GPIOs](components/pcm5102a.md#vox-01-wiring)
and use the DAC jack with your line input. Hold BOOT for about one second.
After PicoTTS renders the OLED phrase, it plays through the DAC. The OLED
shows `PLAYING` and then `WAV READY`. Use the same WAV download command
above to save that render.

## Try offline text generation

The optional ESP32-S3 build runs TinyStories 260K locally. It opens a
story with `The little bird` at boot. Hold BOOT for about one second to
render the sentence shown on the OLED. During the render, TinyStories
prepares one continuation in the background. A short BOOT press selects
the continuation, waiting if it is still being generated. You can also
advance the story with short presses alone. The WAV download retrieves the
last rendered sentence, even after the OLED advances. Reset the board to
start a fresh story.

The model has a 128-token window with up to 32 tokens reserved for the next
sentence. It drops whole old sentences as needed. The OLED preview still
fits in 60 characters. The serial log reports the seed, setup and
inference times, history length and eviction, throughput and free heap.
Finish a WAV download before requesting another sentence.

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
  tests/tinystories_test.cpp main/text/tinystories.cpp -o build/host/tinystories_test
build/host/tinystories_test build/llm-assets/stories260K.bin build/llm-assets/tok512.bin
```

## Run the bring-up checks

1. Save the startup log. Look for an ESP32-S3 with two cores, flash and
   PSRAM matching the [module capacity](docs/ARCHITECTURE.md#hardware-baseline),
   and nonzero available internal and PSRAM heap. If PSRAM initialization
   fails, check the module marking and octal settings in `sdkconfig`.
2. Verify the OLED shows `VOX-01` and a readable multiline phrase. Check
   orientation, left edge and word breaks. If blank, read the probe error
   in the serial log, check the wiring and address, and reset after fixing it.
3. Press and release BOOT through a full cycle. The OLED and serial log
   should advance in sync and wrap to the first phrase. Hold BOOT for a
   second and confirm it starts one render and leaves the selection in place
   when released.

Record observed results in [PLAN.md](docs/PLAN.md). The instructions follow
the pinned ESP-IDF guide and the project's configuration. A successful local
target build or hardware run requires the evidence recorded there.
