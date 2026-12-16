# VOX-01 architecture

This document owns the technical design. [CONCEPT.md](CONCEPT.md) owns musical
behavior and [PLAN.md](PLAN.md) tracks implementation and verification.

## Firmware today

The ESP-IDF project lives at the repository root. One native C++ component
under `main/` runs in the FreeRTOS main task.

| Source | Responsibility |
| --- | --- |
| [`main/main.cpp`](../main/main.cpp) | Boot diagnostics, BOOT polling, phrase selection and rendering orchestration. |
| [`main/board/`](../main/board) | Board pin assignments and OLED bus settings. |
| [`main/controls/`](../main/controls) | BOOT debounce and press duration. |
| [`main/display/`](../main/display) | SH1106 I²C driver, bitmap font and text layout. |
| [`main/text/`](../main/text) | Built-in phrases and optional TinyStories inference. |
| [`main/audio/`](../main/audio) | PicoTTS synthesis and its borrowed mono PCM16 view. |
| [`main/transport/`](../main/transport) | WAV formatting and debug export over UART0. |

Build configuration lives in [`sdkconfig.defaults`](../sdkconfig.defaults).
It targets ESP32-S3 with a 3 MiB factory app partition for the English voice
resources, DIO flash at 40 MHz and octal PSRAM at 40 MHz. ESP-IDF tests PSRAM
at boot. Large ordinary allocations can use PSRAM for the PicoTTS workspace,
with internal heap reserved for peripheral needs. The synthesizer keeps
the last complete PCM buffer in PSRAM and retains it if a subsequent
render fails. The application keeps that buffer stable during WAV export.
The Mac utility requests the export with a serial command and decodes
prefixed base64 lines separately from console logs. The future
`AudioPlayer` will consume prepared PCM through I²S/DMA to the PCM5102A.

### Optional on-device text generation

[The TinyStories generator](../main/text/tinystories.cpp) runs the pinned
`stories260K` FP32 checkpoint with its 512-entry vocabulary, a 128-token
context and a fixed English opening. It retains the tokens of the displayed
sentences in RAM. TinyStories replays the recent story as input
when preparing a new sentence. The window reserves up to 32 tokens for the
next sentence and evicts whole old sentences when needed. Reset clears
the story. The model was trained to continue children's stories.

Each new sentence uses the OLED's printable characters and fits in 60
bytes. The application preview and PicoTTS use the same sentence. A
failed generation preserves the story and selects a built-in phrase.

Starting a render asks a separate FreeRTOS task to prepare one continuation.
The main task sends the visible sentence to PicoTTS and retains its WAV
until a new render succeeds. The task publishes the continuation through
a one-item queue. A short BOOT press takes that result, waiting if needed.
When no result was requested, a short press generates one directly.
Repeated renders of the same selection share the pending continuation.

The optional build embeds the checkpoint and tokenizer in application
flash. Each generation copies the weights to aligned PSRAM and allocates
the inference workspace there. Both allocations are released after each
generation. The inference task yields between tokens. The serial
measurements include these yields and prompt processing. The flash layout and WAV transport use the existing design.

The [TinyStories model card](https://huggingface.co/karpathy/tinyllamas)
lists MIT for the checkpoint. The inference implementation adapts the
[llama2.c reference](https://github.com/karpathy/llama2.c/tree/350e04fe35433e6d2941dce5a1f53308f87058eb)
under the included [MIT license](../main/text/llama2c-LICENSE).

## Hardware baseline

| Item | Design |
| --- | --- |
| ESP32-S3 N16R8 | Nominal 16 MiB Quad SPI flash and 8 MiB octal PSRAM. |
| SH1106 OLED | 128×64 I²C breakout. The driver probes `0x3c` first and tries `0x3d` if the device does not acknowledge. Transfers use 100 kHz and a two-column RAM offset. |
| PCM5102A | Planned I²S DAC. |
| TL072 | Candidate for the future analog output stage with a suitable dual-rail supply. |
| TX-6 | Listening and prototype audio test equipment. |

### Bring-up pin assignments

| Signal | Connection |
| --- | --- |
| OLED SDA / SCL | GPIO 8 / GPIO 9 |
| OLED VCC / GND | 3.3 V if supported by the breakout / common ground |
| Onboard BOOT | GPIO 0, active low |
| Future DAC BCLK / WS / DOUT | GPIO 4 / GPIO 5 / GPIO 6, reserved |

GPIO 4–6 and 8–9 are outside the flash and PSRAM interface on the
ESP32-S3-WROOM-1 N16R8. GPIO 0 is a boot strap. Confirm the specific board's
pinout and BOOT switch wiring before connecting hardware.
[Module datasheet](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf)
· [ESP32-S3 GPIO reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/peripherals/gpio.html)

Use pull-ups to 3.3 V on SDA and SCL. Check the breakout's voltage, I²C
address and panel alignment. Some breakouts use `0x3d` or a different
visible offset within the controller's 132 RAM columns.
[SH1106 datasheet](https://resource.heltec.cn/download/oled/SH1106_V2.3.pdf)

Eurorack trigger and CV need input protection and level conversion before
they reach ESP32 GPIO or ADC. Analog output and rack power are separate
hardware design work.

## Planned system design

### Planned prototype with desktop generation and embedded playback

```mermaid
flowchart TD
    G[TextGenerator] --> S[SpeechSynthesizer]
    S --> D[AudioProcessor / Vocoder]
    D --> P[PreparedPhrase: text + PCM + metadata]
    P --> T[Desktop transport / Wi-Fi]
    P --> DP[Desktop audio output: development only]
    T --> R[ESP32 transport receiver]
    R --> B[PhraseBank / PSRAM]
    C[Controls: button, future Trigger/CV] --> A[Application]
    A --> B
    B --> A
    A --> AP[AudioPlayer]
    AP --> I[I2S DMA]
    I --> DAC[PCM5102A]
    A --> UI[Display]
    UI --> OLED[SH1106]
```

Desktop orchestrates text generation, TTS, DSP and delivery. Firmware owns physical controls, selected topic/direction, playback decisions and display. Before the DAC arrives, the desktop can play a phrase on a button event from ESP32; this is a temporary development mode, not the target timing architecture.

The desktop baseline uses templates, one voice and one vocoder, with offline
WAV output for listening. Add alternatives through the component contracts
when comparisons require them.

### Future standalone architecture

Replace remote phrase preparation with embedded generation, embedded TTS, and/or embedded DSP as justified by tests. Preserve the same conceptual `PreparedPhrase` contract and playback pipeline. Desktop and firmware use separate native implementations; shared concepts do not imply shared source code across Python and C++.

### Growth of the source tree

Keep one ESP-IDF component with feature directories under `main/` while
its current boundaries suffice. The
target split is native ESP-IDF firmware and a separate local-first Python
desktop package. Introduce `firmware/`, its component directories, and
`desktop/` with its own packaging and tests when the work benefits from
that layout. Keep the firmware entry point focused on boot and composition.
Reusable code belongs to its owning component with explicit
`REQUIRES` or `PRIV_REQUIRES` dependencies and public headers only for
cross-component APIs. Shared protocol specs, fixtures, experiments and
hardware files can gain their own locations when they exist. Keep
experiments out of runtime dependencies.

## Component responsibilities and boundaries

| Component | Input → output | Ownership / restrictions |
| --- | --- | --- |
| `TextGenerator` | `PhraseRequest` → text | Templates, grammar, Markov or LLM; no TTS, playback or device access. |
| `SpeechSynthesizer` | Text + voice settings → PCM | TTS backend (e.g. Piper on desktop); no knowledge of musical direction or DAC. |
| `AudioProcessor` | PCM + DSP settings → PCM | Vocoder, normalization/conversion, fades where appropriate for rendering; no network or UI. |
| `PhrasePreparer` (application service) | Request + render settings → `PreparedPhrase` | Composes generator, TTS and DSP; does not drive hardware. |
| `PhraseBank` | Prepared phrases + selection key → next phrase | Bounded storage, readiness, no immediate repetition when alternatives exist; no generation in playback path. |
| `AudioPlayer` | Prepared PCM → playback events | Playback scheduling, I2S/DMA or desktop sink, retrigger/stop handling; no HTTP, TTS or screen rendering. |
| `Display` | Immutable `UiState` → pixels | Text wrapping, status, current/next text; no phrase selection or playback decisions. |
| `Controls` | GPIO/ADC input → control events | Debounce, edge detection, eventual CV mapping; no generation or DSP. |
| `Transport` | Wire payloads ↔ domain data | Connection, parsing, validation, error reporting; no playback policy. |
| `Board` | Configuration → hardware assignments | Pins, peripheral configuration; no domain logic. |
| `Application` | Control / playback / preparation events → state + commands | Owns selection, coordinates components and exposes UI state. |

Dependencies flow from application orchestration toward component APIs. Peer components should not call each other arbitrarily. Hardware adapters may depend on board configuration, but domain logic must not depend on GPIO, I2S, HTTP, U8g2 or Piper. No circular dependencies.

Use lightweight interfaces or functions where an alternative implementation is needed. A Python `Protocol`, a C++ interface or a callable may be appropriate, but do not introduce inheritance, dependency injection containers or generic plugin systems just for future flexibility.

## Core data contracts

The definitions below are conceptual, language-neutral contracts. Implement only fields required by the current milestone; keep desktop/firmware wire schemas explicit and versioned.

```text
Direction = one of the musical directions defined in CONCEPT.md

PhraseRequest
    topic_id
    direction
    optional seed / generation constraints

AudioFormat
    sample_rate_hz
    channels
    sample_encoding

PreparedPhrase
    phrase_id
    topic_id
    direction
    text (UTF-8)
    audio_format
    pcm_data
    optional generator / voice / DSP metadata

UiState
    selected_topic
    selected_direction
    current_phrase (optional)
    next_phrase (optional)
    playback_state
    buffer_readiness
    optional error
```

- Initial transport/playback format: 48,000 Hz, mono, signed 16-bit little-endian PCM. TTS may render at a different native sample rate; convert at an explicit pipeline boundary.
- Internally use PCM/audio buffers, not encoded WAV files. DSP can use normalized floating-point arrays and convert back at the output boundary.
- WAV is a convenient file, fixture and transport container. Parse chunks safely; do not assume every WAV has a fixed 44-byte header. Reject unsupported formats and oversize payloads.
- Preserve phrase ID, text and associated audio as one logical unit so display and playback cannot refer to different phrases.
- Make buffer ownership, capacity and lifetime explicit. Never free or overwrite data being played. Keep an immutable prepared buffer or an equivalent safe ownership scheme.
- Store large prepared audio buffers in PSRAM when appropriate; allocate DMA-capable staging buffers according to the ESP-IDF driver and target memory requirements.

## Real-time playback design

- Snapshot topic and direction at trigger time through atomic access or
  serialized application state, then select prepared PCM from that bank.
- Prepare and refill bounded per-key queues in background tasks. Keep
  readiness and playback state independent because the two can change
  concurrently.
- If an ISR is used, capture the event and signal a task with ISR-safe APIs.
  Keep allocations, logging, networking and display work in task context.
- Keep generation, TTS, DSP rendering, networking and display I/O outside
  the trigger-to-audio path. Keep UI and network activity lower priority,
  with bounded queues. Avoid blocking, allocations, long locks and excess
  copies in the playback path.

### Memory budget

At 48 kHz mono PCM16, audio uses 96,000 bytes/second. A 4-second phrase is about 375 KiB. Five such phrases per direction for three directions require about 5.49 MiB before overhead. The 8 MiB PSRAM is a nominal capacity, not an available heap guarantee. Start with a small configurable bank, inspect free heap/largest blocks, and enforce limits for phrase duration, payload and total stored bytes. Keep DMA/internal SRAM needs separate.


## Desktop and device communication

Start with the simplest transport appropriate to the milestone: serial JSON events for initial bring-up if useful, then local Wi-Fi/HTTP for audio transfer. Do not implement both unless needed.

Potential HTTP API (proposed; stabilize when implementing transport):

| Endpoint | Responsibility |
| --- | --- |
| `GET /health` | Connectivity and protocol version |
| `GET /status` | Selection, playback state, available buffer capacity |
| `POST /audio` | Upload one prepared phrase with metadata and WAV payload |
| `POST /trigger` | Software trigger for development/testing |
| `POST /stop` | Stop playback for development/testing |

Use a documented versioned metadata schema and a binary WAV body or multipart request; choose one format when implementing. Validate IDs, sizes, format and integrity. Acknowledge readiness only after complete validation and safe installation into the bank. Reject over-capacity uploads and preserve the currently playing buffer. Keep debug endpoints on a trusted local network; do not expose them to the Internet. Device-initiated control events for desktop preview can use a simple polling/event mechanism when needed; this is not part of local trigger timing.

## Open technical decisions

- Final production pinout and display variant.
- Final text generation approach and whether any LLM adds sufficient musical value.
- TTS engine/voice and license for a future distributed product; Piper is a desktop candidate, not an embedded commitment.
- Exact vocoder design, carrier, pitch controls and whether live DSP is needed.
- Transport wire schema, provisioning, persistent settings and offline behavior.
- Final Eurorack electrical design, output level, supply and protection circuits.

Resolve these through implementation and measurements rather than prematurely locking the project to a technology.
