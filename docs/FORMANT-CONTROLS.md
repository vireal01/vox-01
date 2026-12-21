# Panel voice controls

The OLED Controls rows show the three physical knobs in left-to-right order.

| Physical control | Pico | Formant | PSOLA | Diphone |
| --- | --- | --- | --- | --- |
| Left | Pitch, 50–200% | Pitch, 80–220 Hz | Pitch, 80–220 Hz | Unit resampling |
| Center | Rate, 20–250% | Voicing, 0–100% | Speed, 0.5–2.0× | Speed, 0.5–2.0× |
| Right | Original / FLG+CHORUS | Eight presets | Original / FLG+CHORUS | Original / FLG+CHORUS |

The optional CMU voice also uses Original / FLG+CHORUS on the right, with
fixed pitch and rate. Pico and Diphone use 100% gain and PSOLA uses full
voicing. Formant's center knob supplies absolute voicing to every preset.
Formant uses F4, zero overlap/jitter/shimmer, breathiness 0.047 and the
existing firmware gain of 0.7. Rhythm owns the durations in Rhythm mode.
Voice Lab additionally applies its host F1 gain and join patches.

The right knob uses the calibrated, filtered and inverted voltage travel.
The nominal zones at startup are:

| Panel % | Formant preset |
| --- | --- |
| 0–12 | 1 Sub |
| 13–24 | 2 Velvet |
| 25–37 | 3 Neutral |
| 38–49 | 4 Forward |
| 50–62 | 5 Bright |
| 63–74 | 6 Glass |
| 75–87 | 7 Thin |
| 88–100 | 8 FLG+CHORUS (Neutral with effects) |

Pico, PSOLA, Diphone and CMU use 0–49% for Original and 50–100% for
FLG+CHORUS. A transition after initialization requires one additional
percentage point past the nominal switching position in the direction
of travel. Moving within a preset zone leaves prepared and in-flight
renders eligible. Crossing into another zone invalidates stale PCM and
reuses pending text. Continuous controls still refresh prepared speech.
Audio already playing finishes with its original settings.

The standard Voice cycle is Pico → Formant → PSOLA → Pico. The opt-in
[Diphone profile](VOICE-ENGINE-EXPERIMENT.md#diphone-on-esp32-s3) inserts
DIPHONE after PSOLA.
