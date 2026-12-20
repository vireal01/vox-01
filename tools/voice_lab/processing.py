"""Desktop-only eSpeak synthesis and post-processing for Voice Lab WAVs."""

from array import array
from io import BytesIO
import math
from pathlib import Path
import shutil
import subprocess
import wave


def slider(key, label, low, high, default, step=1):
    return dict(key=key, label=label, min=low, max=high, default=default, step=step,
                integral=all(type(value) is int for value in (low, high, default, step)))


def select(key, label, options, default):
    return dict(key=key, label=label, options=options, default=default)


def run(args, data=None):
    result = subprocess.run(args, input=data, capture_output=True, timeout=15, check=False)
    if result.returncode:
        raise ValueError(result.stderr.decode(errors="replace").strip()[-1000:]
                         or f"{Path(args[0]).name} exited with status {result.returncode}.")
    return result.stdout


class Processing:
    def __init__(self, helper):
        self.helper = str(helper)
        if not helper.is_file():
            raise SystemExit("Build desktop DSP with tools/voice_lab/start.sh first.")
        self.ffmpeg = shutil.which("ffmpeg")
        self.espeak = shutil.which("espeak-ng")
        if not self.ffmpeg or not self.espeak:
            raise SystemExit("Install desktop dependencies with brew install espeak-ng ffmpeg.")
        voices = {}
        for identifier, label, path in self.voice_rows("--voices"):
            if not path.startswith(("mb/", "!v/")):
                voices.setdefault(identifier, label.replace("_", " "))
        variants = [("", "Default")]
        for _, label, path in self.voice_rows("--voices=variant"):
            if path.startswith("!v/"):
                variants.append((path[3:], label.replace("_", " ")))
        self.speech = [dict(field, group="eSpeak NG") for field in [
            select("voice", "Voice", sorted(voices.items()), "en-us"),
            select("variant", "Variant", variants, ""),
            slider("pitch", "Pitch", 0, 99, 50),
            slider("speed", "Speed (WPM)", 80, 450, 175),
            slider("amplitude", "Amplitude", 0, 200, 100),
            slider("word_gap", "Word gap (10 ms at default speed)", 0, 100, 0),
        ]]
        modes = [(int(mode), f"{bitrate} bit/s" + (" (700C)" if bitrate == "700" else ""))
                 for mode, bitrate in (line.split() for line in run([self.helper, "modes"]).decode().splitlines())]
        if not modes:
            raise SystemExit("The installed Codec2 library has no supported speech modes.")
        self.effects = {"none": [], "voclib": [
            slider("bands", "Bands", 4, 96, 32),
            slider("filters", "Filters per band", 1, 8, 6),
            slider("reaction", "Reaction time (s)", 0.002, 2.0, 0.03, 0.001),
            slider("shift", "Formant shift ×", 0.25, 4.0, 1.0, 0.01),
            select("carrier", "Carrier type", [(0, "Saw"), (1, "Pulse"), (2, "Noise")], 0),
            slider("carrier_pitch", "Carrier pitch (Hz)", 30, 600, 110),
            slider("mix", "Wet mix (%)", 0, 100, 100),
        ], "codec2": [select("codec_mode", "Codec mode", modes, modes[0][0])],
            "lpc": [slider("frame_size", "Frame size (samples at 8 kHz)", 128, 640, 512, 16)]}
        self.effects.update({
            "granular": [slider("grain_ms", "Grain size (ms)", 10, 160, 55),
                         slider("scatter_ms", "Position scatter (ms)", 0, 150, 45),
                         slider("grain_speed", "Grain playback ×", 0.5, 2.0, 0.85, 0.01)],
            "frequency_shift": [slider("shift_hz", "Frequency shift (Hz)", -1000, 1000, 115)],
            "wavefold": [slider("drive", "Drive ×", 1.0, 24.0, 8.0, 0.1)],
            "feedback_delay": [slider("delay_ms", "Delay (ms)", 5, 500, 94),
                               slider("feedback", "Feedback (%)", 0, 95, 78)],
            "amplitude_mod": [slider("rate_hz", "Rate (Hz)", 0.5, 200.0, 18.0, 0.5),
                              slider("depth", "Depth (%)", 0, 100, 85)],
            "sample_hold": [slider("hold_hz", "Update rate (Hz)", 100, 16000, 1750)],
            "phase_distortion": [slider("rate_hz", "Modulation rate (Hz)", 0.5, 200.0, 45.0, 0.5),
                                 slider("depth", "Depth (%)", 0, 98, 94)],
        })
        for effect in self.effects.keys() - {"none", "voclib", "codec2", "lpc"}:
            self.effects[effect].append(slider("mix", "Wet mix (%)", 0, 100,
                                               50 if effect == "feedback_delay" else 100))
        def modulation(feedback_max, feedback_default):
            return [slider("rate_hz", "LFO rate (Hz)", 0.05, 8.0, 0.35, 0.05),
                    slider("depth", "LFO depth (%)", 0, 90, 75),
                    slider("feedback", "Feedback (%)", 0, feedback_max, feedback_default)]

        daisy = {
            "daisy_autowah": [slider("wah", "Wah (%)", 0, 100, 100),
                             slider("level", "Resonant gain ×", 0.1, 4.0, 2.0, 0.1)],
            "daisy_chorus": [slider("delay_ms", "Delay (ms)", 1, 35, 16), *modulation(80, 20)],
            "daisy_decimator": [slider("downsample", "Downsample (%)", 0, 100, 28),
                               slider("bits", "Bit depth", 2, 16, 5)],
            "daisy_flanger": [slider("delay_ms", "Delay (ms)", 0.1, 7.0, 2.8, 0.1),
                             *modulation(95, 60)],
            "daisy_overdrive": [slider("drive", "Drive (%)", 0, 100, 65)],
            "daisy_pitch_shift": [slider("semitones", "Pitch shift (semitones)", -24.0, 24.0, -7.0, 0.1),
                                  slider("window_ms", "Window (ms)", 20, 120, 55),
                                  slider("flutter", "Flutter (%)", 0, 100, 0)],
            "daisy_phaser": [slider("center_hz", "Center (Hz)", 100, 4000, 700),
                            *modulation(75, 35)],
            "daisy_reverb": [slider("feedback", "Feedback (%)", 0, 98, 86),
                            slider("cutoff_hz", "Damping cutoff (Hz)", 200, 7000, 4500)],
        }
        for effect, fields in daisy.items():
            mix = 40 if effect == "daisy_reverb" else 100
            self.effects[effect] = [*fields, slider("mix", "Wet mix (%)", 0, 100, mix)]
        self.effects = {effect: [dict(field, group="Effect") for field in fields]
                        for effect, fields in self.effects.items()}

    def voice_rows(self, option):
        for line in run([self.espeak, option]).decode().splitlines()[1:]:
            columns = line.split()
            if len(columns) >= 5:
                yield columns[1], columns[3], columns[4]

    @staticmethod
    def values(fields, controls):
        if not isinstance(controls, dict) or set(controls) - {field["key"] for field in fields}:
            raise ValueError("Invalid synthesis or DSP controls.")
        values = {}
        for field in fields:
            key = field["key"]
            value = controls.get(key, field["default"])
            if "options" in field:
                valid = any(type(value) is type(choice) and value == choice
                            for choice, _ in field["options"])
            else:
                valid = (type(value) in (float, int) and field["min"] <= value <= field["max"]
                         and (not field["integral"] or
                              type(value) is int and (value - field["min"]) % field["step"] == 0))
            if not valid:
                raise ValueError(f"Invalid value for {key}.")
            values[key] = value
        return values

    def convert(self, data, input_rate, output_rate):
        if input_rate == output_rate:
            return data
        source = [] if input_rate is None else ["-f", "f32le", "-ar", str(input_rate), "-ac", "1"]
        return run([self.ffmpeg, "-hide_banner", "-loglevel", "error", "-threads", "1",
                    *source, "-i", "pipe:0", "-map", "0:a:0", "-ac", "1",
                    "-ar", str(output_rate), "-f", "f32le", "pipe:1"], data)

    @staticmethod
    def wav(samples):
        # Apply a single gain for headroom, avoiding sample-by-sample clipping.
        samples = array("f", samples)
        peak = max(map(abs, samples), default=0.0)
        gain = 32767 * min(1.0, 0.95 / peak) if peak else 32767
        out = BytesIO()
        with wave.open(out, "wb") as stream:
            stream.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
            stream.writeframes(array("h", (round(value * gain) for value in samples)).tobytes())
        return out.getvalue()

    def synthesize(self, text, controls):
        value = controls
        voice = value["voice"] + ("+" + value["variant"] if value["variant"] else "")
        data = run([self.espeak, "--stdout", "--stdin", "-D", "-b", "1", "-v", voice,
                    "-p", str(value["pitch"]), "-s", str(value["speed"]),
                    "-a", str(value["amplitude"]), "-g", str(value["word_gap"])], text)
        pcm = array("f", self.convert(data, None, 16000))
        if not pcm:
            raise ValueError("eSpeak NG returned no audio.")
        return self.wav(pcm)

    def apply(self, dry, effect, values):
        if effect == "none" or values.get("mix") == 0:
            return dry
        with wave.open(BytesIO(dry), "rb") as stream:
            if (stream.getnchannels(), stream.getsampwidth(), stream.getframerate()) != (1, 2, 16000):
                raise ValueError("DSP requires mono PCM16 at 16 kHz.")
            samples = array("h", stream.readframes(stream.getnframes()))
        source = array("f", (sample / 32768 for sample in samples))
        args = [str(value) for key, value in values.items() if key != "mix"]
        if effect == "voclib":
            # voclib's top center is below 12 kHz before shifting. Keep the
            # shifted center below Nyquist without oversampling every render.
            shift = values["shift"]
            rate = 32000 if shift <= 1.25 else 48000 if shift <= 2 else 96000
            args.append(str(rate))
        else:
            rate = {"codec2": 8000, "lpc": 32000}.get(effect, 16000)
        audio = self.convert(source.tobytes(), 16000, rate)
        wet = array("f", self.convert(run([self.helper, effect, *args], audio), rate, 16000))
        # An odd frame count can round at the 8 kHz conversion boundary.
        count = len(source)
        wet = wet[:count]
        wet.extend([0.0] * (count - len(wet)))
        mix = values.get("mix", 100) / 100
        if effect == "voclib":
            dry_energy = sum(sample * sample for sample in source)
            wet_energy = sum(sample * sample for sample in wet)
            gain = min(32, math.sqrt(dry_energy / wet_energy)) if wet_energy else 1
        else:
            gain = 1
        # Apply a short envelope to the processed signal at the WAV boundaries.
        return self.wav(source[i] * (1 - mix) + wet[i] * mix * gain * min(1, i / 48, (count - 1 - i) / 48)
                        for i in range(count))
