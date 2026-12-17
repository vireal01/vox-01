#!/usr/bin/env python3
"""Download and measure the raw PicoTTS preset experiment from VOX-01."""

import argparse
from array import array
from dataclasses import dataclass
import hashlib
import io
import math
from pathlib import Path
import statistics
import sys
import time
import wave

from fetch_wav import receive_wav

SAMPLE_RATE = 16_000
PRESETS = (
    ("01_normal", (100, 100, 100)),
    ("02_deep", (60, 80, 100)),
    ("03_slow", (90, 55, 100)),
    ("04_giant", (50, 65, 100)),
    ("05_nervous", (130, 150, 100)),
    ("06_tiny", (170, 120, 100)),
    ("07_sharp", (150, 100, 100)),
    ("08_alien", (190, 75, 100)),
)


@dataclass
class Capture:
    wav: bytes
    frames: int
    peak: int
    clipped: int
    rms: float
    f0_hz: float
    sha256: str
    synthesis_us: int
    capacity: int
    internal_free: int
    psram_free: int

    def row(self, name):
        return (
            f"| {name} | {self.frames / SAMPLE_RATE:.3f} | {self.synthesis_us / 1000:.1f} "
            f"| {self.frames * 2:,} | {self.capacity:,} | {self.peak:,} | {self.clipped} "
            f"| {self.rms:.1f} | {self.f0_hz:.1f} | {self.internal_free:,} "
            f"| {self.psram_free:,} | `{self.sha256}` |"
        )


def median_f0(samples, peak):
    """Estimate pitch from periodic, high-energy PCM windows using YIN lags."""
    periods = []
    min_lag, max_lag = 16, 320  # 50 to 1,000 Hz
    for start in range(0, len(samples) - 2 * max_lag, 320):
        window = samples[start:start + 2 * max_lag]
        if max(map(abs, window)) < peak * 0.12:
            continue
        cumulative = 0
        differences = [1.0]
        for lag in range(1, max_lag + 1):
            # Two-sample stride reduces analysis cost and keeps lag resolution.
            delta = sum((window[j] - window[j + lag]) ** 2 for j in range(0, max_lag, 2))
            cumulative += delta
            differences.append(delta * lag / cumulative if cumulative else 1.0)
        for lag in range(min_lag, max_lag):
            if (differences[lag] < 0.20 and
                    differences[lag] < differences[lag - 1] and
                    differences[lag] <= differences[lag + 1]):
                periods.append(SAMPLE_RATE / lag)
                break
    return statistics.median(periods) if periods else 0.0


def capture(port, selector, expected):
    port.write(f"\nVOX_GET_WAV {selector}\n".encode("ascii"))
    port.flush()
    deadline = time.monotonic() + 25
    while time.monotonic() < deadline:
        line = port.readline(320).strip()
        if line.startswith(b"VOXWAV ERROR "):
            raise ValueError(line.decode("ascii"))
        if line.startswith(b"VOXPRESET "):
            _, reply_id, *metrics = line.decode("ascii").split()
            if reply_id != selector:
                raise ValueError(f"Expected preset {selector}, received {reply_id}")
            pitch, rate, gain, elapsed, size, capacity, internal, psram = map(int, metrics)
            if (pitch, rate, gain) != expected:
                raise ValueError(f"Incorrect settings for preset {selector}")
            break
    else:
        raise TimeoutError(f"No response for preset {selector}. Check the experiment image and port.")

    data = receive_wav(port)
    with wave.open(io.BytesIO(data), "rb") as wav:
        if wav.getframerate() != SAMPLE_RATE:
            raise ValueError("Expected PicoTTS native 16 kHz audio")
        frames = wav.getnframes()
        pcm = wav.readframes(frames)
    if len(pcm) != size or size > capacity or elapsed <= 0:
        raise ValueError(f"Invalid device measurements for preset {selector}")

    samples = array("h", pcm)
    if sys.byteorder != "little":
        samples.byteswap()
    peak = max(map(abs, samples))
    if max(samples) == min(samples):
        raise ValueError(f"Preset {selector} contains no varying audio")
    clipped = sum(sample in (-32768, 32767) for sample in samples)
    rms = math.sqrt(sum(x * x for x in samples) / frames)
    return Capture(data, frames, peak, clipped, rms, median_f0(samples, peak),
                   hashlib.sha256(pcm).hexdigest(), elapsed, capacity, internal, psram)


def verify(captures, plain, slow, half_gain, plain_after):
    normal, deep, _, _, nervous, _, sharp, _ = captures
    if len({item.sha256 for item in captures}) != len(PRESETS):
        raise ValueError("Two presets have identical PCM hashes")
    if not (slow.frames > normal.frames > nervous.frames and
            deep.frames > normal.frames):
        raise ValueError("Measured durations do not confirm the requested rate changes")
    if not (0 < normal.f0_hz < sharp.f0_hz and sharp.f0_hz > normal.f0_hz * 1.20):
        raise ValueError("Pitch-only control did not measurably raise F0")
    if not 0.40 < half_gain.rms / normal.rms < 0.60:
        raise ValueError("Gain-only control did not approximately halve RMS")
    for name, item in (("Normal", normal), ("Post-experiment plain text", plain_after)):
        if item.frames != plain.frames or not 0.90 < item.rms / plain.rms < 1.10:
            raise ValueError(f"{name} has {item.frames} frames at RMS {item.rms:.1f}. "
                             f"Original plain text has {plain.frames} frames at RMS {plain.rms:.1f}.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="ESP32-S3 serial port")
    parser.add_argument("--output", type=Path,
                        default=Path(__file__).resolve().parents[1] / "sample")
    args = parser.parse_args()
    paths = [args.output / f"{name}.wav" for name, _ in PRESETS]

    try:
        import serial
    except ImportError:
        parser.exit(1, "Install pyserial with python3 -m pip install pyserial.\n")

    try:
        for path in paths:
            if path.exists():
                raise FileExistsError(f"Output already exists: {path}. Use a fresh --output directory.")
        with serial.Serial(baudrate=115200, timeout=1, write_timeout=2) as port:
            port.port = args.port
            port.dtr = False
            port.rts = False
            port.open()
            port.reset_input_buffer()

            def run(selector, expected):
                print(f"Capturing {selector}…", file=sys.stderr, flush=True)
                return capture(port, selector, expected)

            plain = run("00", (100, 100, 100))
            captures = [run(name[:2], config) for name, config in PRESETS]
            slow = run("09", (100, 55, 100))
            half_gain = run("10", (100, 100, 50))
            plain_after = run("00", (100, 100, 100))

        verify(captures, plain, slow, half_gain, plain_after)
        args.output.mkdir(parents=True, exist_ok=True)
        for path, recording in zip(paths, captures):
            with path.open("xb") as out:
                out.write(recording.wav)
    except (OSError, ValueError, EOFError, wave.Error) as err:
        parser.exit(1, f"{err}\n")

    print("| Render | Duration (s) | Synthesis (ms) | PCM (B) | Capacity (B) | Peak "
          "| Rail samples | RMS | Median F0 (Hz) | Internal free (B) | PSRAM free (B) | PCM SHA-256 |")
    print("| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |")
    for (name, _), recording in zip(PRESETS, captures):
        print(recording.row(name))
    for name, recording in (("Plain text before", plain), ("Rate only, 55%", slow),
                            ("Gain only, 50%", half_gain), ("Plain text after", plain_after)):
        print(recording.row(name))


if __name__ == "__main__":
    main()
