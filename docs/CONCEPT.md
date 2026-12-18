# VOX-01 product concept

VOX-01 is the working name for a standalone Eurorack speech instrument. It
turns short spoken phrases into playable material through speech synthesis
and vocoder processing. Musical responsiveness, sound quality and
reliability guide design choices.

## Playing the instrument

1. Select a topic and one musical direction: **Sensation**, **Memory** or
   **Question**. English is the initial language.
2. Preview the next phrase on the OLED. If the selection stays the same, the
   next trigger plays that exact text. Refresh the preview when selection
   changes or a phrase is consumed.
3. Trigger again to hear a different phrase for the same topic and direction
   when an alternative is available. The display and audio must refer to the
   same phrase.

A trigger uses a prepared phrase so playback can start promptly. If the
current selection has no prepared phrase, show that it is unavailable and
skip playback or reuse a same-selection phrase if the policy explicitly
allows it. Provisional retrigger behavior is monophonic: fade out the current
phrase briefly and start the next one.

## Intended experience

- For prepared phrases, the provisional local trigger-to-analog-onset targets
  are a median of 10 ms or less and a 95th percentile of 20 ms or less.
  Confirm the thresholds with listening and measurements, including retriggers.
- Avoid audible dropouts or clicks during normal playback while display and
  communications are active.
- A planned visual layer gives the three selectable renderers — Pico, Formant
  and PSOLA — distinct characters. The selected character shows a thinking
  animation while a phrase is being generated and a speaking animation during
  playback. See [PLAN.md](PLAN.md) for its proposed scope and approval status.
- Standalone offline operation is the long-term goal. A local language model
  is optional. The value comes from the prepared phrases and their sound.
- Product name, panel layout, final retrigger and unavailable-phrase behavior,
  and future language configuration remain open.

See [ARCHITECTURE.md](ARCHITECTURE.md) for the technical design and
[PLAN.md](PLAN.md) for milestone scope and verification.
