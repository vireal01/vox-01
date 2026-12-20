"""Check desktop speech and DSP against a running Voice Lab (pass its base URL)."""

from array import array
from io import BytesIO
import json
import sys
from urllib.error import HTTPError
from urllib.request import Request, urlopen
import wave


BASE = sys.argv[1].rstrip("/")


def render(preset, *, paired=False):
    request = Request(BASE + "/api/render", json.dumps(dict(preset, includeDry=paired)).encode(),
                      {"Content-Type": "application/json"})
    with urlopen(request, timeout=30) as response:
        return response.read(), response.headers


def frames(wav, peak_limit):
    with wave.open(BytesIO(wav), "rb") as stream:
        assert (stream.getnchannels(), stream.getsampwidth(), stream.getframerate()) == (1, 2, 16000)
        pcm = array("h", stream.readframes(stream.getnframes()))
    peak = max(map(abs, pcm))
    assert 0 < peak <= peak_limit, peak
    return len(pcm)


def check_effect(preset, effect, values, dry):
    body, headers = render(dict(preset, dsp={"effect": effect, "controls": values}), paired=True)
    split = int(headers["X-Wet-Bytes"])
    wet, paired_dry = body[:split], body[split:]
    assert paired_dry == dry and wet != dry
    assert frames(wet, 31130) == frames(dry, 32768)
    assert float(headers["X-DSP-Ms"]) > 0
    return float(headers["X-DSP-Ms"])


with urlopen(BASE + "/api/schema") as response:
    schema = json.load(response)

engines = ("formant", "psola", "pico", "phoneme", "diphone", "diphone-v1", "espeak")
lightweight = ("granular", "frequency_shift", "wavefold", "feedback_delay",
               "amplitude_mod", "sample_hold", "phase_distortion")
daisy = ("daisy_autowah", "daisy_chorus", "daisy_decimator", "daisy_flanger",
         "daisy_overdrive", "daisy_pitch_shift", "daisy_phaser", "daisy_reverb")
effects = ("voclib", "codec2", "lpc", *lightweight, *daisy)
for engine in engines:
    preset = {"version": 1, "engine": engine, "mode": "free", "text": "The moon is blue."}
    dry, _ = render(preset)
    bypass, _ = render(dict(preset, dsp={"effect": "none", "controls": {}}))
    assert bypass == dry
    times = [check_effect(preset, effect, {}, dry) for effect in effects]
    print(f"{engine:12s} " + " ".join(f"{effect} {elapsed:.1f} ms" for effect, elapsed in zip(effects, times)))

preset = {"version": 1, "engine": "espeak", "mode": "free", "text": "This is a radio test.",
          "controls": {"voice": "en-us", "pitch": 30, "speed": 190, "word_gap": 8, "amplitude": 80}}
dry, _ = render(preset)
for mode, _ in schema["dsp"]["codec2"][0]["options"]:
    check_effect(preset, "codec2", {"codec_mode": mode}, dry)
for shift in (0.25, 4):
    check_effect(preset, "voclib", {"shift": shift, "bands": 96, "filters": 8, "carrier": 2}, dry)
for frame_size in (128, 640):
    check_effect(preset, "lpc", {"frame_size": frame_size}, dry)
dry_mix, _ = render(dict(preset, dsp={"effect": "voclib", "controls": {"mix": 0}}))
assert dry_mix == dry

for effect in (*lightweight, *daisy):
    fields = schema["dsp"][effect]
    controls = {field["key"]: field["max"] for field in fields}
    check_effect(preset, effect, controls, dry)
    if effect in daisy:
        controls = {field["key"]: field["min"] for field in fields}
        controls["mix"] = 100
        render(dict(preset, dsp={"effect": effect, "controls": controls}))
    controls["mix"] = 0
    dry_mix, _ = render(dict(preset, dsp={"effect": effect, "controls": controls}))
    assert dry_mix == dry
    controls["mix"] = 101
    try:
        render(dict(preset, dsp={"effect": effect, "controls": controls}))
    except HTTPError as error:
        assert error.code == 400
    else:
        raise AssertionError(f"Invalid mix was accepted by {effect}.")

granular_preset = dict(preset, dsp={"effect": "granular", "controls": {}})
assert render(granular_preset)[0] == render(granular_preset)[0]

try:
    render(dict(preset, dsp={"effect": "codec2", "controls": {"codec_mode": 7}}))
except HTTPError as error:
    assert error.code == 400
else:
    raise AssertionError("Invalid Codec2 mode was accepted.")

for engine in ("formant", "psola"):
    rhythm = {"version": 1, "engine": engine, "mode": "rhythm", "text": "The moon is blue."}
    rhythm_dry, _ = render(rhythm)
    for effect in ("lpc", *lightweight, *daisy):
        check_effect(rhythm, effect, {}, rhythm_dry)

first = {"effect": "wavefold", "controls": {"drive": 8}}
second = {"effect": "daisy_flanger", "controls": {}}
bypass = {"effect": "none", "controls": {}}
assert render(dict(preset, dsp=[]))[0] == dry
assert render(dict(preset, dsp=first))[0] == render(dict(preset, dsp=[first]))[0]
body, headers = render(dict(preset, dsp=[first, bypass, second, first]), paired=True)
split = int(headers["X-Wet-Bytes"])
wet, source = body[:split], body[split:]
assert source == dry and frames(wet, 31130) == frames(dry, 32768)
assert render(dict(preset, dsp=[first, second, first]))[0] == wet
assert render(dict(preset, dsp=[first, first, second]))[0] != wet
assert render(dict(preset, dsp=[first, second]))[0] != wet
assert render(dict(preset, dsp=[bypass] * 100 + [first]))[0] == render(dict(preset, dsp=first))[0]
try:
    render(dict(preset, dsp=[first, {"effect": "invalid"}]))
except HTTPError as error:
    assert error.code == 400
else:
    raise AssertionError("Invalid DSP chain was accepted.")

disabled = dict(second, enabled=False)
assert render(dict(preset, dsp=[first, disabled, first]))[0] == render(dict(preset, dsp=[first, first]))[0]
assert render(dict(preset, dsp=[first, dict(disabled, enabled=True), first]))[0] == wet
audio, headers = render(dict(preset, dsp=[disabled]), paired=True)
assert audio == dry and "X-Wet-Bytes" not in headers and float(headers["X-DSP-Ms"]) == 0
try:
    render(dict(preset, dsp=[dict(second, enabled="false")]))
except HTTPError as error:
    assert error.code == 400
else:
    raise AssertionError("Invalid DSP enabled flag was accepted.")

print("Desktop DSP smoke passed.")
