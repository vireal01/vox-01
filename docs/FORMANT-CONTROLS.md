# Formant and PSOLA control mapping

Formant and PSOLA use the same three controls. Read them left to right, which
matches the OLED Controls rows from top to bottom:

| Physical control | OLED row | Parameter | Range |
| --- | --- | --- | --- |
| Left | Top | `pitchHz` — base pitch | 80–220 Hz |
| Center | Middle | `speed` — speaking rate | 0.5–2.0 |
| Right | Bottom | `voicing` — voicing amount | 0.0–1.0 |

The Voice button cycles the active renderer in this order: Pico → Formant →
PSOLA → Pico. It no longer switches the potentiometers to F0 contour values.
The main menu's Voice row displays the current renderer; there is no separate
engine or preset selector screen. Pico uses its own Pitch/Rate/Gain mapping,
recorded in [the Pico evaluation notes](../sample/README.md#controls).

The firmware snapshots these settings when it starts preparing a phrase. Pot
or Voice changes invalidate queued renders; audio already playing is unchanged.
Formant volume is `0.7`; PSOLA volume is `1.0`. `durationMs` remains `0`, so
duration follows `speed`. PSOLA's voicing parameter blends noise into
naturally voiced phonemes; it does not affect naturally unvoiced phonemes.
The same mapping does not imply identical sound or response between the two
renderers.
