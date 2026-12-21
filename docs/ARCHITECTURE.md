# VOX-01 architecture

This document owns the technical design. [CONCEPT.md](CONCEPT.md) owns musical
behavior and [PLAN.md](PLAN.md) tracks implementation and verification.

## Desktop Voice Lab

[`tools/voice_lab/`](../tools/voice_lab) contains an HTML/JS client, loopback
Python server and native C++ render CLI. The server validates version 1
preset requests and starts a bounded renderer process. The CLI supplies the
UI's control schema and defaults, reuses `experiment_tools`, G2P, the rhythm
scheduler and the WAV header from `main/`, and calls Pico's pinned C core
with file-based English resources. The host CLI owns the diphone bank.
For eSpeak NG, the server uses the local CLI and its installed voice data.
Any engine's rendered PCM can pass through the independent desktop DSP
helper. Native effects and the DaisySP adapter in `tools/voice_lab/`
process mono PCM at 16 kHz. ReverbSC is dynamically linked from
DaisySP-LGPL. FFmpeg handles sample-rate conversion for voclib, Codec2
and Soundpipe. A paired render returns the final wet WAV and the original dry WAV.
The server applies the DSP stages in order, feeding each wet WAV into
the next stage. Bypass returns the source WAV directly. Version 1 presets
store an ordered `dsp` array of stages with effect, controls and an
optional enabled flag that defaults to true. Disabled stages are skipped.
The browser and API also accept a legacy single effect object. Files
without DSP settings load with an empty chain.
The [experiment guide](VOICE-ENGINE-EXPERIMENT.md#desktop-voice-lab) describes
engine differences and the audition procedure.

## Firmware today

The ESP-IDF project lives at the repository root. One native C++ component
under `main/` runs the application and its FreeRTOS workers.

| Source | Responsibility |
| --- | --- |
| [`main/main.cpp`](../main/main.cpp) | Boot diagnostics, menu, playback and WAV orchestration. |
| [`main/board/`](../main/board) | Board pin assignments and OLED bus settings. |
| [`main/controls/`](../main/controls) | BOOT debounce and press duration, panel button debounce, EC11 quadrature decoding and menu navigation. |
| [`main/display/`](../main/display) | SH1106 I²C driver, bitmap font and menu rendering. |
| [`main/text/`](../main/text) | Procedural topic packs and bounded English phrase generation. |
| [`main/audio/`](../main/audio) | PicoTTS synthesis, optional CMU SLT and TinyTTSTools PSOLA/Formant engines, prepared phrase FIFO and PCM5102A I²S playback. |
| [`main/transport/`](../main/transport) | WAV formatting and debug export over the configured serial console. |

Build configuration lives in [`sdkconfig.defaults`](../sdkconfig.defaults).
It targets ESP32-S3 with a 3 MiB factory app partition for the English voice
resources, DIO flash at 40 MHz and octal PSRAM at 40 MHz. ESP-IDF tests PSRAM
at boot. Large ordinary allocations can use PSRAM for the PicoTTS workspace,
with internal heap reserved for peripheral needs. The phrase bank
allocates three PCM slots in PSRAM. Up to two slots contain ready
phrases. The third lets the app retain the playing or most recent phrase
while the producer fills a replacement. Each slot contains text and its
mono PCM16 view. Trigger and BOOT consume the oldest ready slot and request
a refill. Repeat reuses the most recent slot for the active selection.
A dedicated monophonic I²S task plays each submitted buffer and signals
completion. The app task continues to poll controls and refresh the menu.

Only the app commits topic and preset changes. A shared lock protects
selection, pending text and FIFO publication. Each change increments the
synthesis revision. The producer snapshots the revision and preset when
rendering and checks the revision again at publication. Topic changes
also increment a separate text revision and discard pending text. Text
generation may finish across a preset change if the topic revision still
matches. This also distinguishes a fresh selection from an earlier visit
to the same topic or preset.

A preset change returns ready PCM slots to the existing pool and puts their
texts ahead of any text pending synthesis. The two-entry limit covers ready
phrases and pending texts together. The producer renders pending texts in
order before asking the text generator for more. Each replacement uses a
slot from the three-slot PSRAM pool.

The Mac utility requests the most recent playback buffer with a serial
command and decodes prefixed base64 lines separately from console logs.
Repeat and new exports require the retained playback slot to match the
active selection revision. After a selection change, the app holds an old
slot until playback and any already-started WAV transfer finish, then
releases it. The playback task only signals completion.

The optional CMU experiment extends the selection revision with an engine ID.
The producer renders the same pending text using either PicoTTS or the CMU
SLT diphone bank, and publication rejects stale selections. CMU reads its
16 kHz PCM units from the flash-embedded bank into the existing PSRAM slot;
its fixed pitch and rate do not use Pico presets. A missing pair is bridged
with recorded silence only when both boundary units exist, otherwise rendering
fails and is discarded so later text can be prepared. The experimental build
uses a separate 12 MiB app partition. See the
[CMU build and limitations](VOICE-ENGINE-EXPERIMENT.md#cmu-slt-firmware-experiment).

The optional TinyTTSTools integration provides Formant and PSOLA alongside
PicoTTS. The physical Voice button cycles Pico → Formant → PSOLA → Pico, and
the main menu displays the current renderer inline. The right pot selects a
preset for each renderer. See the [panel mapping](FORMANT-CONTROLS.md).

The phrase FIFO selection carries the Formant timbre and a flag for the
Flanger → Chorus chain. The producer applies the chain to 16 kHz PCM before
publication, using the pinned MIT DaisySP processors with Voice Lab defaults.
A render uses an internal delay state and one temporary float buffer in
PSRAM. Frame count and viseme timing stay aligned. A selection change
invalidates stale prepared PCM. Current playback continues with the audio it
already owns.
The opt-in Diphone build uses the same prepared phrase slots and native
whole-sequence adapter as Voice Lab. Both renderers use a two-block ADPCM
cache over the immutable pinned bank. The [Diphone experiment](VOICE-ENGINE-EXPERIMENT.md#diphone-on-esp32-s3)
owns build settings and control mapping.
The phrase producer reserves a 12 KiB FreeRTOS stack in TinyTTSTools builds
for the vocoders' per-phoneme DSP. Other profiles reserve 6 KiB. Resetting a
viseme timeline only resets its event count.
The separate TinyTTS neural voice is not included in the firmware build.
See [Pico controls](../sample/README.md#controls) and
[Formant/PSOLA controls](FORMANT-CONTROLS.md).

The [preset catalog](../main/audio/voice_presets.hpp) retains Pico's internal
normal synthesis configuration. The PicoTTS adapter maps it to native levels,
with the standard settings using plain text. The PCM callback briefly yields
during long renders so the FreeRTOS idle task can run. The opt-in
`VOX_VOICE_PRESETS` experiment shares the catalog and uses its own app
entry point, fixed phrase and single PSRAM capture buffer. The [evaluation report](../sample/README.md) records the
control mapping, measurements and capture commands.

The [240 MHz panel profile](../README.md#build-the-full-panel-firmware-with-faster-picotts)
uses a patched Pico worker that waits on a FreeRTOS task notification.
The adapter receives completion after the entire submission has arrived
and Pico has delivered its last PCM block. The core retains `-Og` and
the existing cooperative yields.

`main/display/viseme_artwork.hpp` contains three closed full frames and four
replacement patches per renderer, packed in SH1106 page-major order. Pico
uses the A2 face and the A3 teeth pose. Idle, preparation and playback
share each renderer's closed speaking base. Each viseme replaces the whole
mouth rectangle. The closed pose copies the rectangle directly from the
renderer's base. Formant and PSOLA timelines are captured in the same render
pass. Each production `sayPhoneme()` call marks the current output PCM sample
count before writing
that phone. This preserves the pinned vocoder sequence and counts PSOLA's
2× output-rate conversion. A bounded 256-event timeline is retained with each
prepared phrase for Repeat. Pico uses a gated 50 ms absolute-mean envelope from
dry prepared PCM; it is an amplitude animation, not phoneme alignment.
For a Pico-only asset package, run
`python3 tools/import_visemes.py ASSET_DIRECTORY /tmp/vox-pico-only.generated.hpp`.
Compare the five arrays with the supplied header, then replace only those
five Pico declarations in the shared header. The asset host test checks the
source PNG geometry and exact patch reconstruction.

The playback task publishes an atomic PCM cursor corrected by four 128-frame
DMA blocks. The app selects the latest event at that cursor. At 100 kHz,
a Pico mouth update sends 72 image bytes across three pages, plus I²C
overhead, at up to 20 Hz. Menu, playback and engine transitions use a full
frame of 1024 image bytes and take priority over partial updates. The avatar
is the default screen. It shows the selected renderer at rest and during
preparation, and animates the playing phrase's renderer during playback.
Each musical beat advances both pupils through left, center, right and
center. The phase starts centered, advances to left on the first beat and tracks the
same unsigned `dac_playback::beat_count()` used by quantized playback. It
continues across hidden screens, engine changes, FREE/BEAT and click mute.
Missed beats advance the phase by their count modulo four. The clock
currently publishes internal beats. The menu's `EXT*` selection is a placeholder.

`main/display/eye_artwork.hpp` stores a one-page rectangle with the original
eye outlines and the old pupils removed, plus separate pupil positions and
bitmasks. Each gaze copies the eye background, then draws both pupils. Gaze
updates send 21 image bytes for Pico, 42 for Formant and 30 for PSOLA, plus
I²C overhead. Eye and mouth rectangles occupy disjoint pages and update
independently. A full redraw composes both poses and takes priority.
A failed partial write leaves its region dirty. A failed full write forces
another full redraw before partial updates can resume.

An encoder press or turn opens the main menu. An opening turn also moves
the selection. Encoder presses and turns restart the 10-second inactivity
timer. The menu takes priority over the avatar while open. Moving a pot
updates voice controls and temporarily shows the values over the menu or
avatar. The values stay visible for one second after the last change.
Encoder input returns directly to menu navigation. Display I/O stays in
the app task.

ESP Timer samples the six [MVP1 panel inputs](MVP1-WIRING.md#проверка-органов-управления)
every millisecond. Debounced button actions and complete EC11 quadrature
cycles reach the app through a bounded queue. Encoder taps emit on release.
The encoder hold returns from nested screens. The 128 × 64 SH1106 shows the
main menu, topic grid and clock controls. The Voice row displays the active
renderer; the physical Voice button cycles it. The main menu shows the ready
count. Control events are recorded on the serial console.

The [MVP1 potentiometers](MVP1-WIRING.md#потенциометры-speed-и-chaos)
use ADC1 oneshot and ESP32-S3 curve-fitting calibration at 6 dB for Speed
and 2.5 dB for Chaos and Tone. Tone uses provisional travel limits pending
measurement. A low-priority FreeRTOS task takes the median of five
reads per channel every 20 ms, smooths voltage and applies
separate calibrated limits and endpoint dead zones. It logs raw, mV and
normalized readings. A saturated ADC channel holds its last valid position
and logs a warning while the other channels continue to update.

### Procedural text generation

The [procedural generator](../main/text/procedural.cpp) reads compiled topic
tables from flash. It combines authored phrases and constrained templates,
bounds the result to 60 ASCII bytes plus the terminator, and tracks recent
phrases to limit immediate repetition. The producer uses the Mixed mode.
The [TinyStories experiment](../main/text/tinystories.cpp) remains available
as standalone source under its [MIT license](../main/text/llama2c-LICENSE).

A single FreeRTOS producer generates text and synthesizes speech before
publishing each pair. The bank requests two entries at boot and on topic
changes, and one replacement each time the app consumes an entry. On
dual-core ESP32-S3 the producer runs on the other core from the app task.

### Rhythmic speech preparation

RHYTHM extends the existing quantized trigger. The producer analyzes the
text, then schedules phone and rest spans on a sample grid using a snapshot
of tempo, length, subdivision, pattern and selection revision. The Formant
and PSOLA render adapters fill the same PCM buffers used by FREE and BEAT.
Planned rests are silent samples. A failed plan cannot enter the ready FIFO.

#### RHYTHM patterns

The planner uses the selected grid to place speech groups inside the chosen
phrase length. The first group starts at the playback beat. In every pattern,
if a group reaches its maximum phoneme durations before the next boundary,
the planner fills the remaining time with silence.

| Pattern | Speech group | Timing and rests |
| --- | --- | --- |
| WHOLE | The entire phrase | The first phoneme starts on the beat. Phone durations follow their natural proportions within the available time, subject to the duration profile. The planner fills any unused time at the end with silence. |
| WORDS | One word | Each word starts on a grid boundary. The planner prefers longer slots for words with a longer natural duration. A punctuation boundary between words reserves one grid interval of silence. |
| SYLLABLES | One syllable | Each syllable starts on a grid boundary. The planner favors quarter-note beats for stressed syllables, with a stronger preference for primary stress. The boundary aligns the syllable onset, so any leading consonants precede its vowel. Punctuation between syllable groups reserves one grid interval of silence. |
| SPARSE | One word | Each word starts on a grid boundary. At panel lengths, the planner reserves one grid interval of silence between every pair of words, even without punctuation. |

For example, at 120 BPM with a length of four beats and a 1/8 grid,
all four patterns produce two seconds of PCM. For “Digital connection,”
WHOLE schedules one speech group, WORDS schedules two, SYLLABLES schedules
six, and SPARSE schedules two word groups with a reserved 250 ms rest
between them.

Tempo and rhythm setting changes invalidate stale prepared PCM and cancel
pending playback. Active playback continues with its original buffer.
When text does not fit, the producer tries a bounded number of topical
alternatives. Engine support and timing limits are checked before playback.
See [device checks in PLAN.md](PLAN.md#rhythm-scheduler--local-verification)
for acceptance status.

## Hardware baseline

| Item | Design |
| --- | --- |
| [ESP32-S3 development board](../components/esp32-s3.md) | Main controller and USB console. |
| [SH1106 OLED](../components/sh1106-oled.md) | I²C display for the selected phrase and status. |
| [PCM5102A DAC](../components/pcm5102a.md) | I²S-to-line-out module for the rendered phrase. |
| TL072 | Candidate for the future analog output stage with a suitable dual-rail supply. |
| TX-6 | Listening and prototype audio test equipment. |

### Bring-up pin assignments

The component pages describe the physical connectors and wiring.
[board.hpp](../main/board/board.hpp) defines the firmware GPIO assignments.

Eurorack trigger and CV need input protection and level conversion before
they reach ESP32 GPIO or ADC. The planned USB-powered DEV-01 panel and wiring
are specified in [PANEL-CONTROLS.md](PANEL-CONTROLS.md), not yet implemented
in board.hpp. The solderable development assembly, logical KiCad wiring and
BOM are in [hardware/KiCad](../hardware/KiCad/README.md) and
[hardware/BOM](../hardware/BOM/README.md). DEV-01 adds passive mono line
volume and a buffered EOP output; rack power and a production-level audio
output/protection design remain separate hardware work.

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

Replace remote phrase preparation with embedded generation, embedded TTS, and/or embedded DSP as justified by tests. Preserve the same conceptual `PreparedPhrase` contract and playback pipeline. The Desktop Voice Lab shares the native DSP and G2P sources described above. The phrase-preparation applications run independently.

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

## Clock and metronome

An ESP timer callback uses monotonic microseconds and a fractional phase
accumulator to produce quarter-note events independently of I²S, synthesis and
menu refresh. The callback preserves accumulated phase when it runs late; a
single-entry queue carries the latest beat timestamp to the playback task, which
discards events older than 100 ms. Its continuously generated 16 kHz I²S
stream mixes the metronome click with speech and saturates to PCM16. Callback,
queue, DMA and analog output introduce timing latency; actual jitter and audio
onset are not yet measured. BPM, click enable and volume use atomics.
The firmware expects conditioned Clock In on GPIO 17 and Trigger In on
GPIO 16. The prototype uses non-inverting 3.3 V SN74HC14N outputs. The older DEV schematic
labels these pins Reset and Voice. Neither pin is assigned to another
peripheral in the current firmware. Rising-edge GPIO interrupts queue clock
timestamps for the ESP timer task and the same panel event used by the
physical Trigger button for the app task.

The external pulse train establishes beat phase on its first rising edge and
produces a quarter-note event every configured number of pulses per quarter
note (2 PPQN for [OP–XY SYNC8](https://teenage.engineering/guides/op-xy/how-to)).
See [board settings](../main/board/board.hpp) for the adjustable pulse resolution
and inactivity interval (2 seconds). Each train can prompt once while internal
timing drives playback. The timer publishes quarter notes from the selected
source through the same beat counter and metronome queue. When external edges
stop, clocked playback waits for the next edge train or a manual change to
Internal. A new train re-anchors phase to its first edge.

RHYTHM preparation uses the measured external quarter-note tempo while
External is active, clamped to the supported 40–240 BPM range. It uses
the configured internal BPM until an external quarter note interval has
been measured. Within a train, the estimator ignores one-BPM jitter
and requires two agreeing measurements to change the prepared tempo.
Already playing PCM finishes at its rendered tempo.

Settings are volatile. Sync FREE submits Trigger and Repeat immediately.
In BEAT and RHYTHM modes the app task waits for the next observed clock
event and then submits playback; it rejects empty, pending and playing requests, cancels on
selection changes or WAV export, and drops requests if more than one beat
has elapsed. The app polling and I²S DMA buffers introduce additional onset
latency; beat-to-audio offset and jitter require hardware measurement.
