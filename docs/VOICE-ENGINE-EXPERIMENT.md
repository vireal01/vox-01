# Voice engine experiment — work in progress

The current ESP32-S3 firmware offers PicoTTS, Formant and PSOLA. The
physical Voice button cycles these renderers in that order; the main menu shows
the selected name inline. TinyTTS remains host-only. Target builds and app
flashing pass. Device timing has been measured, while listening comparisons,
exported device WAV comparison and full control verification remain open. A
separate optional CMU SLT build is documented below, but the current three-mode
Voice cycle does not select CMU.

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
`PICO_CHECKOUT`, and optional TinyStories assets in `LLM_ASSETS`, build the
three-mode Pico/Formant/PSOLA firmware with the default 3 MiB application
partition:

```sh
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/ttstools \
  -D "SDKCONFIG=$PWD/build/ttstools/sdkconfig" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO_CHECKOUT" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D "VOX_LLM_ASSETS=$LLM_ASSETS" build
```

Omit `VOX_LLM_ASSETS` when building with the built-in text phrases. This
profile does not include CMU or the separate TinyTTS neural voice. The tested
TinyStories image is nearly full in the 3 MiB partition; its size and remaining
space are recorded in [PLAN.md](PLAN.md#streaming-phoneme-experiment--firmware-integration-device-verification-pending).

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
`CORPUS`, `TOOLS`, `PICO`, and optionally `LLM_ASSETS` point to local assets:

```sh
python3 scripts/build_cmu_bank.py "$CORPUS" build/cmu-assets/slt.bin
IDF_TARGET=esp32s3 IDF_COMPONENT_MANAGER=0 idf.py -B build/cmu \
  -D "SDKCONFIG=$PWD/build/cmu/sdkconfig" \
  -D "SDKCONFIG_DEFAULTS=$PWD/sdkconfig.defaults;$PWD/main/experiments/sdkconfig.cmu" \
  -D COMPONENTS=main -D "EXTRA_COMPONENT_DIRS=$PICO" \
  -D "VOX_TTS_TOOLS_DIR=$TOOLS" -D "VOX_CMU_BANK=$PWD/build/cmu-assets/slt.bin" \
  -D "VOX_LLM_ASSETS=$LLM_ASSETS" build
```

Omit `VOX_LLM_ASSETS` for the text-stub build. The generated bank and model
weights remain untracked. The experimental partition table reserves a 12 MiB
application partition; flashing it overwrites the existing partition table
and application. Back up the entire flash before changing partition layouts.

This legacy CMU profile has no selection path in the current three-mode
Voice UI. The current Voice cycle and engine name reset to Pico on reboot.
