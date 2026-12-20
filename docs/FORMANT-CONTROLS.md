# Formant and PSOLA control mapping

The OLED Controls rows show the three physical knobs in left-to-right order.

| Physical control | Formant | PSOLA |
| --- | --- | --- |
| Left | Pitch, 80–220 Hz | Pitch, 80–220 Hz |
| Center | Voicing, 0–100% | Speed, 0.5–2.0× |
| Right | Preset, Sub through Thin | Voicing, 0–100% |

Formant uses the [same seven-voice catalog as Voice Lab](../main/audio/formant_presets.hpp).
The center knob supplies absolute voicing to every preset. Formant speed is
1.0× in Free, and the rhythm planner owns durations in Rhythm. The panel
configuration uses F4, zero overlap/jitter/shimmer, breathiness 0.047,
and the existing firmware gain of 0.7. The firmware uses the pinned
TinyTTSTools DSP. Voice Lab additionally applies its host F1 gain and join
patches.

The right knob uses the existing calibrated, filtered and inverted voltage
travel. These are the nominal zones at startup, in normalized panel percent:

| Panel % | Preset |
| --- | --- |
| 0–14 | 1 Sub |
| 15–28 | 2 Velvet |
| 29–42 | 3 Neutral |
| 43–57 | 4 Forward |
| 58–71 | 5 Bright |
| 72–85 | 6 Glass |
| 86–100 | 7 Thin |

After initialization, a transition requires one additional percentage point
past the nominal switching position in the direction of travel. Moving right
inside the current preset zone leaves prepared and in-flight renders eligible.
Moving to another preset invalidates stale PCM and reuses pending text.
Left/center movements still refresh prepared speech. Audio already playing
finishes with its original settings.

The standard Voice cycle is Pico → Formant → PSOLA → Pico. The opt-in
[Diphone profile](VOICE-ENGINE-EXPERIMENT.md#diphone-on-esp32-s3) inserts
DIPHONE after PSOLA. Pico uses its
[Pitch/Rate/Gain mapping](../sample/README.md#controls). PSOLA uses its
existing gain of 1.0, and blends noise into naturally voiced phonemes as
Voicing is reduced.
