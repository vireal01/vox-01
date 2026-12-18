# VOX-01 PicoTTS voice preset evaluation

> The water remembers the cold. Where does the silence go?

All recordings use DiUS **esp-picotts 1.1.3** at
`4ff043750e937587194a5cfc7c8b1bfe494183ae`. The embedded US English voice
`PicoVoice` pairs `en-US_ta.bin` with `en-US_lh0_sg.bin`. The WAV data
is native mono PCM16 little-endian at 16,000 Hz, copied from the ESP32-S3
output callback without host audio processing.
[Component manifest](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/idf_component.yml)
· [Voice resources](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/CMakeLists.txt)
· [Native format](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/include/picotts.h)

## Controls

| Typed setting | Native tag | Integer level range | Native startup level | Native closing-tag reset |
| --- | --- | ---: | ---: | ---: |
| `pitch_percent` | `<pitch level="P">` | 50–200 | 100 | 100 |
| `rate_percent` | `<speed level="S">` | 20–500 | 100 | 100 |
| `gain_percent` | `<volume level="V">` | 0–500 | 50 | 100 |

The typed defaults are 100/100/100. Pitch and rate map directly to native
levels. Gain maps to `V = gain_percent / 2` because plain-text synthesis
starts at a signal-generator multiplier of 0.5. The typed API accepts
even integer gain percentages from 0 to 1,000. It rejects out-of-range and
unrepresentable settings with `ESP_ERR_INVALID_ARG`. Pico's tokenizer also
accepts percent-suffixed relative syntax, with optional signed offsets
around 100% and a 50–200% factor range. The typed API uses integer
levels so the settings refer consistently to the startup voice.

In the ESP32-S3 firmware, the pots map left-to-right to the top-to-bottom
Pico controls: left Pitch (50–200%), center Rate (20–250%), right Gain
(0–200%). Gain is intentionally
limited to a practical span around the 100% default. Each pot move invalidates
queued Pico renders so the next prepared phrase uses the displayed settings.
The Voice button does not change Pico's control mode.
[Tokenizer range checks and tag parsing](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/pico/lib/picotok.c)
· [Pitch and duration controls](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/pico/lib/picopam.c)
· [Signal generator initialization and gain](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/pico/lib/picosig.c)

Every requested preset value is in range. The effective columns report
the configured values relative to the plain-text defaults. Measured F0
and duration also reflect the voice model, phoneme timing and pauses.

| Recording | Requested pitch/rate/gain (%) | Effective pitch/rate/gain (%) | Native P/S/V |
| --- | --- | --- | --- |
| [01 Normal](01_normal.wav) | 100/100/100 | 100/100/100 | 100/100/50 (startup) |
| [02 Deep](02_deep.wav) | 60/80/100 | 60/80/100 | 60/80/50 |
| [03 Slow](03_slow.wav) | 90/55/100 | 90/55/100 | 90/55/50 |
| [04 Giant](04_giant.wav) | 50/65/100 | 50/65/100 | 50/65/50 |
| [05 Nervous](05_nervous.wav) | 130/150/100 | 130/150/100 | 130/150/50 |
| [06 Tiny](06_tiny.wav) | 170/120/100 | 170/120/100 | 170/120/50 |
| [07 Sharp](07_sharp.wav) | 150/100/100 | 150/100/100 | 150/100/50 |
| [08 Alien](08_alien.wav) | 190/75/100 | 190/75/100 | 190/75/50 |

Normal sends the test phrase directly, followed by a NUL byte. For IDs
02–08, substitute the three integers from the native column into this
exact PicoTTS request and terminate it with a NUL byte. The terminal
level-50 command restores startup gain for the next plain-text request.

```text
<pitch level="P"><speed level="S"><volume level="V">The water remembers the cold. Where does the silence go?</volume></speed></pitch><volume level="50">
```

## Device measurements

The capture utility reports WAV duration, device synthesis-call elapsed
time, PCM bytes, capture buffer capacity, peak absolute PCM value,
samples at either 16-bit rail, RMS, estimated median voiced F0, free heap
after capture and SHA-256 of the PCM bytes. Synthesis-call time includes
the PicoTTS task's queue polling and approximately 400 ms idle notification
delay. It excludes WAV transfer and host analysis. The initial plain-text
control also includes engine startup. PicoTTS allocates a 1,100,000-byte
workspace, and the experiment reserves a reusable 320,000-byte PCM buffer
in PSRAM. Free heap columns are snapshots after synthesis. The capture
buffer allows up to 10 seconds, with longer renders returning an error.
[ESP wrapper timing and workspace](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/esp_picotts.c)

In a preliminary board check, explicitly tagging all three startup
levels yielded 3.628 s, compared with 3.496 s for the same plain text.
Both had an estimated median F0 of 170.2 Hz. The final Normal preset
uses plain text. The 132 ms difference shows that markup itself can
affect total duration.

| Render | Duration (s) | Synthesis (ms) | PCM (B) | Capacity (B) | Peak | Rail samples | RMS | Median F0 (Hz) | Internal free (B) | PSRAM free (B) | PCM SHA-256 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 01_normal | 3.496 | 5220.0 | 111,872 | 320,000 | 23,555 | 0 | 4986.3 | 170.2 | 365,239 | 6,944,392 | `084713ef429ac7ad7cd2f5f520816e84275e04241326b8e3be66965bfab906e1` |
| 02_deep | 4.496 | 6440.0 | 143,872 | 320,000 | 30,981 | 0 | 5249.8 | 101.9 | 365,239 | 6,944,392 | `69f4953760abaca2bfebbf7583015b5acbdfa3578d503939f7b88fe4e301cd4a` |
| 03_slow | 6.476 | 8760.0 | 207,232 | 320,000 | 23,305 | 0 | 4615.2 | 152.4 | 365,239 | 6,944,392 | `b3c5c5b57016017fef9ca5cb00920f861fbee6bf5f185cf86bec9fc0d5862cec` |
| 04_giant | 5.500 | 7570.0 | 176,000 | 320,000 | 32,767 | 9 | 5263.6 | 84.4 | 365,239 | 6,944,392 | `e717c1d711256b66ab36113830caba6cc07a6a9ae5093cdab72bbb733f023912` |
| 05_nervous | 2.468 | 4060.0 | 78,976 | 320,000 | 21,737 | 0 | 5492.0 | 222.2 | 365,239 | 6,944,392 | `9c28a696b072946c228c8492c3f208bae7d3ffe256dea0c97abeae2246e86c58` |
| 06_tiny | 3.048 | 4720.0 | 97,536 | 320,000 | 19,072 | 0 | 5722.8 | 285.7 | 365,239 | 6,944,392 | `90bfb3cb6decd4fb976cd613a8c592b021ec0aa037b904084bda2b5386e5043d` |
| 07_sharp | 3.628 | 5420.0 | 116,096 | 320,000 | 20,030 | 0 | 5750.7 | 254.0 | 365,239 | 6,944,392 | `c7a711a0787476729ed2318b263ee7baabffd58d437822d3c4fab1edc64a8383` |
| 08_alien | 4.788 | 6810.0 | 153,216 | 320,000 | 19,375 | 0 | 5492.5 | 320.0 | 365,239 | 6,944,392 | `5eb079f90862f19be04635e5a13a522c4aed9d40d451081843cc0c8ead3cddc8` |
| Plain text before | 3.496 | 5252.7 | 111,872 | 320,000 | 23,592 | 0 | 4985.7 | 170.2 | 365,239 | 6,944,392 | `6d6bfd3d543bbfd23fae1407a51e649609d8eb299d4519cb84ff7cf7f6cbce26` |
| Rate only, 55% | 6.476 | 8690.0 | 207,232 | 320,000 | 23,878 | 0 | 4890.3 | 169.3 | 365,239 | 6,944,392 | `ff04221ddc4c41ae9654cd01189ea4a37b37556f621b393d4d8b471ae7eb1bae` |
| Gain only, 50% | 3.628 | 5390.0 | 116,096 | 320,000 | 11,657 | 0 | 2426.3 | 170.2 | 365,239 | 6,944,392 | `852287d69772f63ca6ad8ec214419da4fa0b84c0dbd2c66b0a5b48dbf2c0e35a` |
| Plain text after | 3.496 | 5180.0 | 111,872 | 320,000 | 23,485 | 0 | 4987.1 | 170.2 | 365,239 | 6,944,392 | `98f2504580ffd4a7d64f6d711a37c0a9c576d1ee28f4f6817c4dc21a50fd3de2` |

All eight requested renders completed. Each is non-silent and has a
distinct PCM hash. Giant reached a 16-bit rail on nine samples. The
native clipping is preserved in the WAV. The other seven presets
contained zero rail samples.

Sharp, the pitch-only preset, raised the estimated median voiced F0
from 170.2 to 254.0 Hz. The rate-only control at 55% lasted 6.476 s
with F0 close to Normal. The 50% gain control produced 48.7% of
Normal's RMS. The two plain-text controls and Normal had the same
duration and estimated F0, with RMS within 0.03%. Their PCM hashes
varied between renders.

## Reproduce

Activate ESP-IDF 5.5.1 and free the board's serial port. These commands
use a fresh SDK config and the embedded US English voice. The preset
image uses the ESP32-S3 native USB Serial/JTAG console. Close any monitor
and set `PORT` to the connected board's port before running them.

```sh
PORT=/dev/cu.YOUR_BOARD_PORT
IDF_TARGET=esp32s3 idf.py -B build/voice-presets \
  -D "SDKCONFIG=$PWD/build/voice-presets/sdkconfig" \
  -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;main/experiments/sdkconfig.voice-presets" \
  -D COMPONENTS=main -D VOX_VOICE_PRESETS=ON build
(cd build/voice-presets && python -m esptool --chip esp32s3 -p "$PORT" -b 460800 \
  --before usb_reset --after watchdog_reset write_flash @flash_app_args)
python scripts/capture_voice_presets.py "$PORT"
```

The app-only flash command assumes the board already has the VOX-01
bootloader and 3 MiB application partition. For a fresh board, use
`@flash_args` to install the full image. For an offline build with an
existing checkout at the pinned revision, set `IDF_COMPONENT_MANAGER=0`
and add `-D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT"` to the build command.

The capture script writes the set to this directory and prints a Markdown
measurements table. Use `--output` with a fresh directory to repeat a
session while keeping the first set. The plain-text, rate-only and
gain-only controls are measured in memory. Flash the normal app image to
return the board to its regular workflow.
