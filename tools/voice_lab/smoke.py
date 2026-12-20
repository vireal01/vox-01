"""Check the native lab renderer and report render latency for one fixed phrase."""

import argparse
import io
import json
import re
import statistics
import struct
import subprocess
import wave


PHRASE = b"The moon is blue."
ENGINES = ("formant", "psola", "pico", "phoneme", "diphone")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer")
    parser.add_argument("pico_resources")
    args = parser.parse_args()
    schema = json.loads(subprocess.check_output([args.renderer, "schema"], timeout=15))
    assert len(schema["formant"]) == 42 and len(schema["presets"]) == 10

    def render(engine, mode="free", *, phrase=PHRASE, **controls):
        result = subprocess.run(
            [args.renderer, "render", engine, mode, args.pico_resources,
             *(f"{key}={value}" for key, value in controls.items())],
            input=phrase, capture_output=True, timeout=15,
        )
        assert result.returncode == 0, result.stderr.decode()
        with wave.open(io.BytesIO(result.stdout)) as audio:
            assert (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) == (1, 2, 16000)
            frames = audio.getnframes()
            samples = audio.readframes(frames)
            assert len(samples) == frames * 2 and any(samples)
        elapsed = float(re.search(rb"^render_ms=(\d+\.\d+)$", result.stderr, re.MULTILINE)[1])
        return samples, frames, elapsed

    baseline = {}
    for engine in ENGINES:
        modes = ("free", "rhythm") if engine in ("formant", "psola") else ("free",)
        for mode in modes:
            runs = [render(engine, mode) for _ in range(5)]
            baseline[engine, mode], frames, _ = runs[0]
            if mode == "rhythm":
                assert frames == 32000
            timings = [run[2] for run in runs]
            print(f"{engine:8} {mode:6} {frames:5} frames · "
                  f"{statistics.median(timings):6.2f} ms median "
                  f"({min(timings):.2f}–{max(timings):.2f} ms)")

    for mode in ("free", "rhythm"):
        fixed = dict(pitch_hz=135, duration_ms=90, jitterPct=0, pitchFallPerSec=0,
                     enableStressPitch=0, enableFormantRandom=0)
        reference, frames, _ = render("formant", mode, **fixed)
        assert reference != render("formant", mode, **fixed, mouthScale=1.5, throatScale=0.65)[0]
        assert frames == render("formant", mode, **fixed, mouthScale=1.5, throatScale=0.65)[1]
        assert reference == render("formant", mode, **fixed, baseF0=250)[0]
        assert reference == render("formant", mode, **fixed, speed=1.5, speedScale=1.5)[0]
    for mouth in (0.5, 1, 1.1, 1.14, 1.18, 1.8):
        pcm, frames, _ = render("formant", phrase=b"The water remembers everything.",
                                pitch_hz=120, mouthScale=mouth, enableF4=1, overlapMs=0,
                                jitterPct=0, shimmerPct=0, breathiness=0.047)
        assert max(map(abs, struct.unpack(f"<{frames}h", pcm))) <= 32766, mouth

    for name in schema["presets"]:
        voice = {key: int(value) if isinstance(value, bool) else value
                 for key, value in schema["presets"][name].items()}
        render("formant", **voice)

    assert baseline["psola", "free"] != render("psola", pitch_hz=165, f0_end_ratio=1.2,
                                               **{"phone.1.modifier": 14})[0]
    for control in ({"pitch_percent": 130}, {"rate_percent": 140}, {"gain_percent": 70}):
        assert baseline["pico", "free"] != render("pico", **control)[0]

    for engine in ("phoneme", "diphone"):
        for control in ({"crossfade": 0}, {"crossfade_ms": 8}, {"fadeout_ms": 13},
                        {"speed": 1.5}, {"volume": 0.6}, {"unit_pitch_hz": 140},
                        {"unit_duration_ms": 50}):
            assert baseline[engine, "free"] != render(engine, **control)[0], (engine, control)
        invalid = subprocess.run([args.renderer, "render", engine, "rhythm", args.pico_resources],
                                 input=PHRASE, capture_output=True, timeout=15)
        assert invalid.returncode != 0 and not invalid.stdout
    for phrase in (b"is", PHRASE):
        controls = {"crossfade_ms": 30}
        standard, _, _ = render("diphone", phrase=phrase, **controls)
        updated, _, _ = render("diphone-v1", phrase=phrase, **controls)
        assert standard != updated, phrase
        controls["crossfade"] = 0
        standard, _, _ = render("diphone", phrase=phrase, **controls)
        updated, _, _ = render("diphone-v1", phrase=phrase, **controls)
        assert standard == updated, phrase
    word, frames, _ = render("diphone-v1", phrase=b"is", crossfade_ms=30)
    samples = struct.unpack(f"<{frames}h", word)
    window = 80  # Five milliseconds at 16 kHz.
    onset = next(index for index in range(0, frames - window + 1, window)
                 if sum(v * v for v in samples[index:index + window]) >= window * 128**2)
    assert onset == 800  # 50 ms retained before the vowel in SIL_IH.
    print("Fixed-control comparisons, ten Formant candidates, engine controls and Diphone joins passed.")


if __name__ == "__main__":
    main()
