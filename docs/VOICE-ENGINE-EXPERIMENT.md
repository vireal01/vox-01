# Voice engine experiment — work in progress

The current ESP32-S3 firmware offers PicoTTS, Formant and PSOLA. The
physical Voice button cycles these renderers in that order; the main menu shows
the selected name inline. The separate opt-in Diphone build adds Diphone
after PSOLA. TinyTTS remains host-only. Target builds and app
flashing pass. Device timing has been measured, while listening comparisons,
exported device WAV comparison and full control verification remain open. A
separate optional CMU SLT build is documented below, but the current three-mode
Voice cycle does not select CMU.

## Desktop Voice Lab

Start the lab using the [macOS command](../README.md#desktop-voice-lab).
`--port 8766` selects another loopback port if needed. Set
`VOX_TTS_TOOLS_DIR` and `VOX_PICO_DIR` to reuse clean checkouts at the
documented pins. Use `--build-only` when running the native checks without
the browser. The server uses Python's standard library.

1. Choose an engine, edit the phrase, and select **Render / Play**. The status
   shows render time, including DSP when active, and audio length. **Auto-preview** renders after
   350 ms of inactivity. **Stop** pauses playback and cancels any pending
   browser preview. **Play current** replays the WAV, including when a browser
   blocks automatic playback. **Export WAV** downloads the current render.
2. Select **Capture A**, change the engine or controls, render the same
   phrase, and select **Capture B**. **Play A** and **Play B** audition the
   captured PCM. Both captures are tied to the exact phrase.
3. Save a named preset in this browser or export it to JSON for sharing and
   backed-up storage. Version 1 stores exact control values, reference text,
   engine, mode, BPM/grid/pattern settings, phoneme overrides and DSP settings.
   Presets saved before the DSP section load in Bypass.
   Edits to the phrase or mode clear position-based overrides. To address
   individual phones, select **Analyze phrase** and choose a numbered phone.
   **Use phrase values** clears that phone's override.

Choose **Topic** beside the phrase editor and click **Generate phrase** to
fill it with a new line from the firmware's Cyberpunk, AI, Glitch or Space
pack. The lab builds those packs with the firmware's compiler and runs the
same procedural generator with a fresh seed for each request. In Rhythm it
tries progressively shorter phrases against the selected engine's timing
profile and current scheduler settings. Generated text stays editable and
triggers playback when **Auto-preview** is enabled.

| Engine | Free | Rhythm |
| --- | --- | --- |
| Formant | All 42 native voice fields, plus pitch, speed, duration, gain, voicing, three F0 ratios and applicable modifiers per phoneme. | Same timbre and prosody path with scheduler-owned durations. |
| PSOLA | Pitch, speed, duration, gain, voicing, F0 ratios and applicable modifiers on the pinned recorded phoneme bank. | Scheduler-owned durations. Voicing and F0 changes depend on phoneme voicing. |
| eSpeak NG | Installed voices and variants, pitch, speed, amplitude and word gap. | Unavailable. eSpeak NG performs its own text analysis and timing. |
| PicoTTS | Pitch, rate and gain percentages using the firmware's prosody units. Up to 127 UTF-8 bytes of plain text. | Unavailable. Pico performs its own text analysis and timing. |
| PhonemeVocoder | Whole sequence on the pinned 8 kHz phoneme bank. Crossfade enable/length, fade-out length, gain, speed, optional unit duration limit and rough unit resampling. | Unavailable. Independent F0 and per-phone scheduling are unavailable. |
| DiphoneVocoder | Whole sequence on the pinned 8 kHz ADPCM diphone bank, with the same join, gain, speed, duration-limit and unit-resampling controls. | Unavailable. Independent F0 and per-phone scheduling are unavailable. |

Explicit pitch replaces the Formant base F0, while stress, jitter, pitch
declination, modifiers and contour ratios can still move the instantaneous
F0. Set pitch to zero to use the engine's voice pitch. In Free, explicit
duration supersedes rate for that phoneme. In Rhythm, the plan supersedes
both speed controls and explicit duration. Timing-only modifiers are
unavailable in Rhythm. The scheduler can reject a phrase that cannot fit
the chosen grid and pattern. For the concatenative engines, speed alters
unit length limits and silence, and recorded audio cannot be stretched
past the available unit. Explicit unit duration supersedes speed. Unit
resampling reads each recording at a ratio relative to a nominal 110 Hz
reference, with the output length still governed by the unit limit and
join heuristics. It can cut off material or hold the last sample.

### Speech post-processing

Select **+** in **DSP** and choose an effect. Add more effects to process
the phrase from the top of the list down. Each stage has its own controls
and **Reset controls** button. Clear **Enabled** to bypass a stage while
keeping its controls and position. Select **×** and confirm to remove it.
An empty chain or stages set to **None / Bypass** play the original audio.
Switching TTS engines retains the chain and all its values.

Select **Render / Play** to audition the result. **Play dry** plays the
original synthesized phrase. **Play current**, **Export WAV** and
**Capture A/B** use the final output. Saved and exported presets include
the whole chain, including which stages are enabled. Older presets load
with their effects enabled.

These desktop effects process the Lab's 16 kHz audio directly and each
has a **Wet mix** slider. Set the mix to zero for the original WAV. They
can be used in any stage and preserve phrase length.

| Effect | Controls and behavior |
| --- | --- |
| Granular synthesis | Overlapping windowed grains with adjustable size, position scatter and playback speed. The scatter repeats for identical renders. |
| Frequency Shifter | Adds a signed Hz offset using a windowed Hilbert filter. The frequency offset applies across the voice spectrum. |
| Wavefolding | Drive pushes the waveform into repeated folds, adding harmonics. |
| Feedback Delay | Adjustable delay and feedback. The wet signal starts at the first echo. The WAV ends at the original phrase boundary. |
| Amplitude Modulation | A sinusoidal envelope with adjustable rate and depth. |
| Sample & Hold | The update rate sets how long the waveform holds each captured sample. |
| Phase Distortion | Modulates a first-order all-pass filter. Modulation rate and depth change the phase response over time. |

The **DaisySP** group adds original upstream processors to the same
16 kHz path. Each effect uses the Lab's **Wet mix** slider and fits the
original WAV length, including any reverb decay.

| DaisySP effect | Controls |
| --- | --- |
| Auto-Wah | Wah amount and resonant gain |
| Chorus | Delay, LFO rate and depth, feedback |
| Decimator / Bitcrusher | Downsampling amount and bit depth |
| Flanger | Delay, LFO rate and depth, feedback |
| Overdrive | Drive |
| Pitch Shifter | Semitone shift, window length and flutter |
| Phaser | Center frequency, LFO rate and depth, feedback |
| ReverbSC | Feedback and damping cutoff |

Chorus and Phaser use the upstream mono engines. ReverbSC averages its
stereo outputs for the Lab's mono WAV. The Lab's existing Wavefolding,
Amplitude Modulation and Sample & Hold cover the corresponding DaisySP
Wavefolder, Tremolo, SampleRateReducer and LGPL Fold behaviors. Decimator
covers both rate reduction and bit crushing in one module.

| Dependency | Version and license | Lab behavior and ESP32-S3 considerations |
| --- | --- | --- |
| [eSpeak NG](https://github.com/espeak-ng/espeak-ng/tree/1.52.0) | Local Homebrew 1.52.0 verified. GPL-3.0-or-later engine with separately licensed files. | Uses the installed data and lists built-in voices and variants. Lab caps word gap at 100 units to bound preview length. A target port would need an API integration, a voice-data and dictionary budget, and distribution review. |
| [voclib](https://github.com/blastbay/voclib/blob/ffccd73b84e2a41b1f06d85ea703fd481ae8c9bb/voclib.h) | `ffccd73b84e2a41b1f06d85ea703fd481ae8c9bb`. MIT No Attribution or public-domain dedication. | Defaults to 32 bands, six filters per band, 30 ms reaction and 1× formant shift. Saw, Pulse, Noise, carrier pitch and wet mix are Lab settings. Noise disables carrier pitch. Processing uses 32, 48 or 96 kHz based on formant shift to keep the upper band centers below Nyquist, then returns to 16 kHz. Wet loudness is matched approximately with a capped gain. A target experiment would need lower processing rates or fewer bands and filters, plus measurements of filter state and CPU cost. |
| [Codec2](https://github.com/drowe67/codec2/tree/06d4c11e699b0351765f10398abb4f663a984f36) | 1.2.0, `06d4c11e699b0351765f10398abb4f663a984f36`. LGPL-2.1, dynamically linked. | Uses 8 kHz encode/decode with separate states and zero-pads the final frame. The selector probes the linked library for modes. A target port would need codebook flash, state heap and per-frame CPU measurements, plus a separate LGPL distribution plan. |
| [Soundpipe LPC](https://github.com/PaulBatchelor/Soundpipe/tree/3efb43bdabd0ed23b17c694292b5a79f1692a3ea) | 1.8.1 source revision `3efb43bdabd0ed23b17c694292b5a79f1692a3ea`, MIT. [openlpc carries its own notice](https://github.com/PaulBatchelor/Soundpipe/blob/3efb43bdabd0ed23b17c694292b5a79f1692a3ea/lib/openlpc/COPYRIGHT.txt). | The stock wrapper runs at 32 kHz and downsamples 4:1 to openlpc. Default frame size is 512 samples. The Lab bounds it to 128–640 for the fixed analysis buffers and compensates the wrapper's one-frame delay. The upstream notice is displayed in the Lab and copied into the build directory. Target evaluation would need frame CPU and buffer measurements plus notice preservation. |
| [DaisySP](https://github.com/daisyAudio/DaisySP/tree/2c72eaf9eac5fc0dca1919d65d606da907832618) | `2c72eaf9eac5fc0dca1919d65d606da907832618`, MIT. | The desktop build compiles the seven processors and copies the upstream license. |
| [DaisySP-LGPL](https://github.com/daisyAudio/DaisySP-LGPL/tree/c89d380c62620d6fee9105c5035e081c9b7ea843) | `c89d380c62620d6fee9105c5035e081c9b7ea843`, LGPL-2.1. | The desktop build compiles ReverbSC as a replaceable dynamic library and copies the upstream license. |
| [FFmpeg](https://ffmpeg.org/legal.html) | System executable. Homebrew 7.1 verified, built with GPL components. | Converts sample rates in the desktop pipeline. An embedded implementation would need its own sample-rate conversion dependency. |
| [SAM](https://github.com/s-macke/SAM#license) | The named port's author explicitly provides no open-source license for the reverse-engineered original. | Integration is blocked pending confirmed rights or a separately approved implementation with clear rights. |

Wet output uses a short edge envelope and peak-based headroom before PCM16
conversion. Codec artifacts can occur within the phrase. The prior Diphone
joins remain available for independent dry audition. ESP32-S3 memory,
latency and redistribution for these desktop dependencies remain unverified.

#### Firmware Flanger → Chorus preset

The [right pot](FORMANT-CONTROLS.md) selects the chain on the ESP32-S3.
It uses the same pinned MIT DaisySP modules as the Lab. Both use a
0.35 Hz LFO, 75% modulation depth and 100% wet mix. Flanger uses 2.8 ms
delay and 60% feedback. Chorus uses 16 ms delay and 20% feedback.
Firmware builds fetch the pinned DaisySP checkout through CMake.
To reuse a local checkout at the same pin, set
`-DFETCHCONTENT_SOURCE_DIR_VOX_DAISYSP=/path/to/DaisySP`.

#### voclib Noise timing on ESP32-S3

The standalone benchmark used the pinned voclib and “The water remembers
everything.” from desktop Formant at 120 Hz. The fixture was resampled
on the Mac to 97,600 float samples at 32 kHz (3.050 s). Settings were
Noise carrier, 32 bands, six filters per band, 30 ms reaction time and
1× formant shift. The DSP ran on one core of the ESP32-S3 at 160 MHz.

| Path | Median of three | Range |
| --- | --- | --- |
| One voclib call, PCM buffers in PSRAM | 7.157224 s | 7.157222–7.157510 s |
| 512-sample blocks in internal RAM, voclib calls only | 7.124838 s | 7.124836–7.124854 s |
| Block input copy and noise generation | 33.188 ms | 33.183–33.189 ms |

The full-buffer and block runs both reported output RMS 0.00264122.
The Mac reference RMS was 0.00264123. The kernel used 84,880 bytes of
internal filter state. The full-buffer run reserved 1,171,200 bytes of
PSRAM for input, carrier and output. The block run used 6,144 bytes of
internal PCM scratch in addition to filter state. TTS, output resampling,
loudness matching, playback and production scheduling were outside the
timed workload.

The standalone app was built with ESP-IDF 5.5.1 and performance
optimization using
`IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -D COMPONENTS=main build`.
The local test app and serial capture are in the ignored
`build/voclib-esp32/` directory. The experiment used application-only
flashing at 0x10000 with the installed partition table.

### Render path and assets

The TinyTTSTools engines use the firmware adapter's English G2P. Formant
synthesizes directly at 16 kHz. PSOLA and the concatenative engines
duplicate the 8 kHz samples into the 16 kHz stream. The output is mono
signed PCM16. Pico uses [the firmware's pinned
core](https://github.com/DiUS/esp-picotts/tree/4ff043750e937587194a5cfc7c8b1bfe494183ae)
and `en-US_ta.bin` / `en-US_lh0_sg.bin` via Pico's file loader. Pico
runs with a fresh engine and its own text analysis in each process.
Firmware-specific scheduling, buffer limits, FreeRTOS yields, seed
sequence and compiler/runtime can affect comparisons. The host process
holds up to 30 seconds of output.

For the desktop Formant experiment, the build applies a [local F1 gain
patch](../tools/voice_lab/formant-f1-gain.patch) to a build copy of the
pinned sources. When `mouthScale < 1`, it corrects the F1 input gain to
keep the resonant peak at the unscaled filter's gain for the same bandwidth.
Across the full mouthScale range, the desktop renderer measures each
phoneme's floating-point peak before converting to PCM, then applies
uniform gain with a pre-normalization ceiling of 14,500 PCM units.
Final gain also uses a per-phoneme peak ceiling of 32,766. This bypasses
the pinned waveform fold for Formant. Gain changes between phonemes
are possible.

At 120 Hz and `mouthScale = 1.14`, “The water remembers everything.”
previously sent 499 samples through the fold and clipped 17 samples at
final gain. The regression check covers this phrase at scales from
0.50 to 1.80.

With zero overlap, the desktop [Formant join patch](../tools/voice_lab/formant-joins.patch)
tapers up to 1.5 ms at each phoneme edge without changing its duration or
mixing adjacent phonemes. The pinned exponential release can leave a
nonzero last sample, which produces an abrupt jump at the join. The taper
brings both sides to zero, including nasal filter tails. Nonzero overlap
keeps the existing crossfade path.

The laboratory executable links samples from the dependency checkout.
No recorded banks are copied into this repository.

- **PhonemeVocoder and PSOLA.** Both use the same MBROLA-derived ARPAbet
  bank. See the recorded-sample terms under [Dependencies and
  format](#dependencies-and-format).
- **DiphoneVocoder.** The bank used by the desktop and opt-in target build contains 1,600 encoded
  units, totaling 994,560 bytes across its sample arrays before linker
  overhead and decoding code. The pinned generation notes attribute the
  current units to TinyTTS's synthesized unit pipeline, with some
  single-take replacements. Review source voice/model terms and notices
  before distributing the linked lab or its bank. The older MBROLA
  generation instructions describe a separate pipeline.
  [Pinned diphone generation notes](https://github.com/pschatzmann/TinyTTSTools/blob/99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1/setup/audio/diphones/README.md)
- **PicoTTS.** Keep the pinned source and English resource notices with
  any distribution.
  [PicoTTS notice](https://github.com/DiUS/esp-picotts/blob/4ff043750e937587194a5cfc7c8b1bfe494183ae/pico/lib/NOTICE)

### Diphone on ESP32-S3

The experimental profile adds DIPHONE after PSOLA in the Voice cycle.
Use Free mode for playback. The controls are:

| Knob | Control | Range |
| --- | --- | --- |
| Left | Unit resampling | 55–165 on a nominal 110 Hz reference, with Native at center |
| Center | Speed | 0.5–2.0× with 1.0 at center |
| Right | Preset | Original / FLG+CHORUS |

Unit resampling changes the source read step inside each unit. A value of
98 reads source samples at 98/110 of the native step, while the unit
timing budget stays in place. Unit limit sets a duration in milliseconds
for individual units, capped by the available audio, and overrides Speed.
The panel leaves Unit limit on Auto, gain at 100% and uses the pinned join defaults.

Build with the usual pinned Pico and TinyTTSTools checkouts. Use the
existing large-app partition profile for this 3,166,320-byte build. It
keeps the bootloader, application start, NVS and PHY offsets the same as
the standard profile.

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/diphone-target \
  -D "SDKCONFIG=$PWD/build/diphone-target/sdkconfig" \
  -D "SDKCONFIG_DEFAULTS=$PWD/sdkconfig.defaults;$PWD/main/experiments/sdkconfig.cmu" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D VOX_DIPHONE=ON -D VOX_DIPHONE_BENCHMARK=ON build
```

The optional benchmark reports five render-only passes and one pass with
the phrase producer's cooperative yields for “The water remembers
everything.” at native unit pitch, speed 1 and gain 1. Regular Diphone
preparation also reports render time through the serial console.

The shared decoder caches two decoded ADPCM blocks. On the Mac, ten calls
per version on the benchmark phrase produced an identical WAV at native
settings and lowered median time from 31.84 to 1.11 ms. Checks at unit
resampling 98, 98 with a 50 ms unit limit, and 1.5× speed with crossfade
disabled also produced byte-identical WAVs.

On ESP32-S3 the cached build produced 51,328 frames (3.208 seconds).
The median of five render-only runs was 601.52 ms
(601.44–603.16 ms). The producer-style run with
cooperative yields took 1063.99 ms. Timing excludes output playback.
The reference benchmark used default controls and Free mode.

For desktop A/B, switch between **DiphoneVocoder** and **DiphoneVocoder
v1**. The two entries share the same pins, phrase and controls. With
crossfade enabled and its duration above zero, v1 uses a bounded offset
search on the shared vowel, based on the similarity of the two recordings.
It caps consonant joins at 3 ms, uses a smooth fade at joins, and preserves
the tail of a final recorded unit before tapering it. Join offsets and
overlaps can change total duration. With crossfade off or at 0 ms, v1
uses the standard path. This join experiment applies to desktop only.

The word “is” is a reference for audition. G2P resolves it to IH and Z,
so it exercises both a shared-vowel join and a consonant join.

For “is,” the embedded SIL_IH recording matches the upstream ADPCM
asset byte-for-byte, and its vowel becomes strong around 80 ms. A desktop
trial that removed 30 ms of the leading silence made the word sound
sharper to the owner, so the trial was reverted.

### Compact Formant preset search

Formant opens in **Compact** with six sliders and a modifier selector.
Pitch starts at 120 Hz and returns to 120 Hz when resetting Compact controls.
**Randomize voice** varies mouthScale, throatScale, spectral tilt and
voicing. Pitch and speedScale retain their current values. Mouth and throat
usually move together, with occasional independent draws. Randomization sets
Modifier to None to keep pitch and timing effects out of the comparison. Auto-preview auditions
each draw when enabled. Save or export a draw to keep its exact values.
Compact fixes F4 on, breathiness at 0.047, and overlap, jitter and shimmer
at zero. Other hidden fields use native defaults. Entering Compact resets hidden settings and
clears individual phoneme overrides. In Rhythm, the scheduler owns timing
and speedScale has no audible effect.

Choose **Advanced** to edit the full Formant configuration and individual
phonemes. Presets with custom hidden values or phoneme overrides open in
Advanced to preserve their settings. Use Advanced for the fixed-duration
audition procedure below.

### Seven panel candidates

The **Panel candidates · dark to bright** group under Formant voices is
ordered as on the firmware’s third knob, from the counterclockwise end to
the clockwise end.

| Position | Candidate | Mouth | Throat | Spectral tilt | Voicing |
| ---: | --- | ---: | ---: | ---: | ---: |
| 1 | Sub | 0.62 | 0.68 | 0.97 | 1.00 |
| 2 | Velvet | 0.87 | 0.90 | 0.86 | 0.96 |
| 3 | Neutral | 1.00 | 1.00 | 0.80 | 1.00 |
| 4 | Forward | 1.08 | 1.12 | 0.71 | 1.00 |
| 5 | Bright | 1.20 | 1.24 | 0.60 | 1.00 |
| 6 | Glass | 1.43 | 1.53 | 0.34 | 1.00 |
| 7 | Thin | 1.28 | 1.39 | 0.47 | 0.91 |

The order runs from darker to brighter at a common fundamental, with Glass
before Thin based on listening. Hollow was dropped because it sounded too
similar to Sub. Each selection keeps the current
Pitch and speedScale and sets Modifier to None. Start comparisons at
120 Hz and speedScale 1.0. Neutral is the proposed starting slot. Compare
adjacent positions at the same phrase and pitch before freezing the order.
Firmware uses seven contiguous positions on the third knob. Pitch and
absolute voicing have separate controls. See the [panel mapping](FORMANT-CONTROLS.md).

### Audition and control decision

The Formant menu contains ten named candidates from the pin, from Adult
Male and Adult Female through Robotic, Stuffy Guy and Extra Terrestrial.
Start with “The moon is blue.” Set phoneme pitch to 135 Hz and duration to
90 ms in Free. Set jitter and pitch fall to zero, disable stress pitch and
formant randomization, and keep the three F0 ratios at 1. Compare changes
in mouth/throat, nasal processing, breathiness and spectral tilt with
the same loudness and phoneme settings. Repeat in Rhythm at 120 BPM,
four beats, eighth-note grid, Syllables. This holds the timing plan constant
between voices. Free and Rhythm can have different absolute durations.

Save the candidates you would use on a patch. Evaluate a discrete preset
selector in place of the Voicing pot only after comparing the breadth and
repeatability of the resulting voices. Pitch and rate are the initial pair
to audition in Free. For a Rhythm-focused mapping, compare pitch and one
continuous timbre control because the scheduler owns rate. Record favorites
and audible tradeoffs before choosing a mapping or an engine for firmware.

### Host measurements

```sh
python3 tools/voice_lab/smoke.py build/voice-lab/render "$VOX_PICO_DIR/pico/lang"
```

Use `build/voice-lab/esp-picotts/pico/lang` for the default checkout.
Five renders per cell on an x86-64 Mac with “The moon is blue.” yielded
these median native times before the Diphone cache was added. Timing includes voice setup, text analysis and
synthesis, and excludes process startup, HTTP and playback.

| Engine | Free | Rhythm |
| --- | ---: | ---: |
| Formant | 2.82 ms | 4.23 ms |
| PSOLA | 2.22 ms | 2.46 ms |
| PicoTTS | 11.63 ms | |
| PhonemeVocoder | 0.85 ms | |
| DiphoneVocoder | 16.12 ms | |

The smoke test checks WAV format, control response and all ten candidates.
With explicit pitch and fixed durations, changing mouth and throat alters
the PCM with the same frame counts in Free and Rhythm. Changing Formant's
base F0 or rate under those overrides leaves the fixed-test PCM equal.
Both default Rhythm renders contain 32,000 frames. Audible character and
preferred controls remain a listening decision.

## Dependencies and format

The adapter was developed against these source revisions:

- [TinyTTS](https://github.com/pschatzmann/TinyTTS/tree/7ee9c5bd74fc6108fca3e57c6a3acd036c759dc7): `7ee9c5bd74fc6108fca3e57c6a3acd036c759dc7`.
- [TinyTTSTools](https://github.com/pschatzmann/TinyTTSTools/tree/99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1): `99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1`.

Check out each project separately at that revision. Do not commit model
weights or generated audio into VOX-01. TinyTTS's 16 kHz LJSpeech weights,
slim dictionary and neural G2P data are needed for the host test below.
The current target build does not embed or load them. Their total size is
approximately 4 MB, exceeding the existing 3 MiB application partition.

The adapter outputs mono signed PCM16 at 16 kHz. Formant is synthesized at
16 kHz; PSOLA synthesizes at 8 kHz and duplicates samples to 16 kHz. This
simple conversion has not been evaluated by listening. TinyTTS must use
a 16 kHz model; another rate is rejected. Its native float PCM is clamped
when converted to PCM16. Relative speed uses TinyTTS length scale, and
independent TinyTTS pitch is unavailable. PSOLA and Formant accept pitch,
speed and individual phoneme parameters; an explicit duration overrides
speed in the upstream API. An empty or overflowing buffer returns failure.

Both libraries describe their code as Apache-2.0, but code licensing does not
establish rights to their model, dictionary or recorded audio data. The
TinyTTSTools [setup documentation](https://github.com/pschatzmann/TinyTTSTools/blob/99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1/docs/SETUP.md)
says its phoneme samples are generated from MBROLA voices. The original
[EN1 database terms](https://github.com/numediart/MBROLA-voices/tree/master/data/en1)
restrict use of the encoded database and require notices. Whether these
terms apply to the generated recordings and their intended redistribution
needs clarification before distributing firmware containing those samples.
Verify the separate TinyTTS model and dictionary terms as well.

## Host checks

With `TINY` and `TOOLS` set to the two pinned checkouts and a C++20 compiler:

```sh
c++ -O3 -std=c++20 -I main -I "$TINY/src" -I "$TOOLS/src" \
  tests/experiment_tiny_test.cpp main/audio/experiment_tiny.cpp \
  main/audio/experiment_tools.cpp main/audio/phoneme_sequence.cpp \
  main/audio/experiment_engine.cpp \
  -o /tmp/vox-engine-test
/tmp/vox-engine-test "$TINY/data/ljspeech16k_weights.bin" \
  "$TINY/data/default_cmudict_slim.bin" "$TINY/data/default_dictionary_model.bin"
```

This only checks short host synthesis, not audible quality, leak freedom or
embedded performance. The controls/overflow test can be built with
`tests/experiment_tools_test.cpp` and `main/audio/experiment_tools.cpp`.

## Listening direction

The owner wants to retain both PSOLA and Formant, including their strange,
artificial character, while experimenting with intelligibility. The initial
small dictionary/rules G2P produced different transcriptions from the full
CMU dictionary for `future`, `remembers` and `nothing` in the fixed comparison
phrase. Full-dictionary and slower/no-word-pause comparisons were rendered on
the host for listening; no preference or hardware result is recorded yet.
The full dictionary increases flash use (upstream estimates around 1.74 MB),
so measure that cost and verify its terms before choosing it for firmware.

## Results and remaining work

No device listening results or exported device WAV comparisons have been
collected for TinyTTS, PSOLA or Formant. PSOLA-profile TinyTTSTools phrase
preparation on ESP32-S3 took 3.010 s for 38,352 output frames after throttling
the firmware yield callback; other observed phrases took 6.036 s and 7.170 s.
The candidate TinyTTSTools revision's upstream suite had 12
of 14 host test executables pass; audio-format decoding and one PSOLA
rising-pitch assertion failed. The firmware profile exposes PSOLA and Formant
presets and applies the control mapping in
[FORMANT-CONTROLS.md](FORMANT-CONTROLS.md). The phrase producer calls the
complete-phrase adapter once with one control snapshot and stores the result
in the prepared-phrase slot; it does not send synthesis chunks directly to
I²S DMA while rendering. The adapter yields after PCM writes to service the
watchdog. PSOLA still allocates internal per-phoneme buffers, so the phrase
buffer bound does not bound total vocoder memory or latency.
The diagnostic PhonemeVocoder receives the whole phoneme sequence so it can
use adjacent-phoneme context; its rate behavior is not equivalent to PSOLA's
stretching and it does not support independent pitch. The candidate TinyTTS allocator calls
`abort()` on allocation failure when C++ exceptions are disabled, as in
the current firmware configuration. Long utterances can exceed available
PSRAM. Safe recovery and memory ownership must be addressed before the
adapter is connected to user triggers. A recommendation between engines must
wait for hardware measurements and listening.

## PSOLA and PhonemeVocoder noise investigation

The owner reported similar digital noise/distortion in the neutral PSOLA and
PhonemeVocoder host phrases, while the separate original `AA.wav` sounded
clean. This suggests checking the shared sources and output path; it does not
establish the cause. The pinned checkout's embedded `AA` bytes match its
`data/audio/arpabet/AA.wav` data chunk exactly (1,049 bytes, zero mismatches),
and its PCM8 decoder converts unsigned samples to signed PCM16. Other units,
transitions and the 8 kHz to 16 kHz conversion remain to be checked. No
full-scale clipping was found in the initial comparison renders. A raw
8 kHz concatenation and separate F, TH and IH samples were prepared locally
for listening; the raw concatenation has abrupt transitions and is not a
production synthesis mode. The owner heard a radio-like coloration in that
raw phrase as well. This makes the shared recordings and their assembly
plausible contributors, but does not isolate bit depth from source quality
or abrupt boundaries. The upstream generation script converts MBROLA output
to unsigned PCM8 at 8 kHz; the checkout contains the converted WAVs, not the
higher-resolution intermediate recordings. Rights to MBROLA-derived recordings
still need verification before selecting or distributing an alternative bank.

## Schwa phoneme-bank host test

An experimental bank for “The water remembers everything.” was built from
[Schwa](https://github.com/Nico-Sanchez/schwa/tree/720907443ddd1811756dc4a73b686c774fc277d7)
revision `720907443ddd1811756dc4a73b686c774fc277d7`. Its `site/audio` files
are 44.1 kHz MP3 recordings from multiple speakers; these were decoded to
mono PCM16 at 16 kHz, leading silence trimmed at -42 dB and capped at
300 ms per unit. The bank contains only the phonemes required by this phrase;
AH uses the schwa sample as an approximation. The original source is lossy,
so the result is PCM16 but not a native lossless 16-bit recording.

The Schwa README identifies most recordings as Wikimedia Commons CC BY-SA 3.0;
its `src/commons.json` records per-phoneme authors and links, but lists the
schwa source as null. Verify provenance and terms for every used recording
before any redistribution, and preserve required attribution/share-alike
notices. The clips and generated audio remain local and are not project assets.

PSOLA and PhonemeVocoder rendered the phrase offline with this temporary bank
at 16 kHz; neither render had full-scale PCM samples. Audible evaluation and
hardware comparison remain open. The mixed speakers, crude trimming and British
vowel approximations make this a source-quality probe rather than a finished
voice bank or controlled bit-depth experiment. The owner reported fewer
artifacts but found the words largely unintelligible. Preserve this result:
a usable candidate should come from one consistently recorded speaker and
include transitions/context, not only isolated phonemes.

## CMU ARCTIC SLT diphone listening probe

The owner found the Schwa mixed-speaker test less noisy but largely
unintelligible. A separate local host probe used the single-speaker CMU ARCTIC
SLT `0.95` release, downloaded from the
[FreeBSD distfiles mirror](https://mirrors.nju.edu.cn/freebsd-ports/distfiles/festival/).
The release's `COPYING` permits use subject to retaining copyright, conditions,
and author names, and marking modifications. Keep that notice with any future
redistribution. The corpus and generated WAVs are not committed.

The corpus contains native mono 16 kHz PCM16 audio and automatically aligned
phoneme labels. For “The water remembers everything.” the probe selected all
20 adjacent phoneme pairs from the same speaker using the complete CMU G2P
dictionary; 10 successive joins happened within the same recording. Two
examples were created, one with hard joins and one with an 8 ms linear
crossfade only at joins between different recordings. This is a fixed-phrase
unit-selection proof of concept, not PSOLA or a general TTS engine. The simple
selection does not optimize prosody or loudness. Both host PCM outputs had
zero samples at full scale. Listening and target measurements remain open.

## Streaming prototype and comparison

`tests/experiment_stream_test.cpp` verifies per-phoneme control reads,
changes in output duration, maximum 160-sample callback blocks and cancellation
for PSOLA and Formant. `tests/experiment_tools_test.cpp` also checks the
PhonemeVocoder diagnostic and rejects a direct pitch override. Compile these
with `main/audio/experiment_tools.cpp` and `main/audio/phoneme_sequence.cpp`,
the project's `main` include path,
and the pinned TinyTTSTools `src` include path, using C++20.

Fifteen host WAVs were generated with the same G2P, Arpabet recordings and
16 kHz PCM adapter for the three phrases in the streaming plan: neutral and
0.65x speed for PSOLA and PhonemeVocoder, plus PSOLA at 180 Hz. No samples
reached PCM16 clipping in those renders. Four additional host WAVs compare
fixed versus changing controls at phoneme index 8. They demonstrate host
rendering, not physical potentiometers, DMA, underruns or analog output.
Generated audio is local and not a versioned project asset.

## TinyTTSTools PSOLA/Formant firmware profile

With the pinned TinyTTSTools checkout in `TOOLS`, PicoTTS checkout in
`PICO_CHECKOUT`, build the
three-mode Pico/Formant/PSOLA firmware with the default 3 MiB application
partition:

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/ttstools \
  -D "SDKCONFIG=$PWD/build/ttstools/sdkconfig" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" build
```

This profile includes Pico, Formant and PSOLA.

## CMU SLT firmware experiment

The optional CMU build links `CMU SLT` alongside PicoTTS and TinyTTSTools.
The current Voice-button cycle intentionally exposes only Pico, Formant and
PSOLA, so CMU is not panel-selectable in this UI. The compact SLT bank
contains one selected diphone
per pair. It does not use PSOLA; pitch, rate and Pico presets do not apply.
Changing engine invalidates prepared PCM but retains generated text so the
bank is refilled for the selected engine. Missing pairs try a transition via
silence, and otherwise the render fails and that text is skipped. It is an experimental unit-selection
voice and may sound less natural than the earlier host sample that selected
multiple context-dependent units per pair.

To reproduce, obtain CMU ARCTIC SLT `0.95` from the
[mirror](https://mirrors.nju.edu.cn/freebsd-ports/distfiles/festival/cmu_us_slt_arctic-0.95-release.tar.bz2)
(the tested archive SHA-256 is
`9fddec16fbfbfb7d4989dff0fe77ccbe31f80b07b57be49d09994aa7a67d6dba`),
extract it outside the repository and retain its `COPYING` notice. The code
and dictionary checkout must be TinyTTSTools at the revision above. The
following assumes ESP-IDF and its dependencies are already active and
`CORPUS`, `TOOLS`, `PICO` point to local assets:

```sh
python3 scripts/build_cmu_bank.py "$CORPUS" build/cmu-assets/slt.bin
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/cmu \
  -D "SDKCONFIG=$PWD/build/cmu/sdkconfig" \
  -D "SDKCONFIG_DEFAULTS=$PWD/sdkconfig.defaults;$PWD/main/experiments/sdkconfig.cmu" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D "VOX_CMU_BANK=$PWD/build/cmu-assets/slt.bin" build
```

The generated bank remains untracked. The experimental partition table reserves a 12 MiB
application partition; flashing it overwrites the existing partition table
and application. Back up the entire flash before changing partition layouts.

This legacy CMU profile has no selection path in the current three-mode
Voice UI. The current Voice cycle and engine name reset to Pico on reboot.
