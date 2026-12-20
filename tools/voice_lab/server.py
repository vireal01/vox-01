"""Serve the desktop voice lab on IPv4 loopback and run its native CLI."""

import argparse
import json
import math
from pathlib import Path
import re
from random import getrandbits
import subprocess
from time import perf_counter
import wave

from processing import Processing
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import BoundedSemaphore
from urllib.parse import urlsplit


ROOT = Path(__file__).resolve().parent
ENGINES = {"formant", "psola", "pico", "phoneme", "diphone", "diphone-v1", "espeak"}
MAX_BODY = 64 * 1024
RENDER_SLOTS = BoundedSemaphore(4)


def render_arguments(payload, generating=False):
    if not isinstance(payload, dict) or type(payload.get("version")) is not int or payload["version"] != 1:
        raise ValueError("Expected a version 1 voice preset.")
    engine, mode, text = (payload.get(key) for key in ("engine", "mode", "text"))
    if not isinstance(engine, str) or engine not in ENGINES or mode not in ("free", "rhythm"):
        raise ValueError("Unknown engine or mode.")
    limit = 127 if engine == "pico" else 511
    if generating:
        # The firmware phrase buffer holds at most 60 bytes. Longer text
        # cannot match a generated phrase, so there is no need to pass it.
        if not isinstance(text, str) or len(text.encode("utf-8")) > 60 or "\0" in text:
            text = ""
    elif (not isinstance(text, str) or not text.strip()
          or len(text.encode("utf-8")) > limit or "\0" in text):
        raise ValueError(f"Enter a phrase of 1–{limit} UTF-8 bytes.")

    arguments = []

    def controls(values, prefix):
        if not isinstance(values, dict):
            raise ValueError("Invalid controls.")
        for key, value in values.items():
            if not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_]*", key) or len(key) > 40:
                raise ValueError("Invalid control name.")
            if type(value) is bool:
                value = int(value)
            if type(value) not in (int, float) or not math.isfinite(value) or abs(value) > 100_000:
                raise ValueError(f"Invalid value for {key}.")
            arguments.append(f"{prefix}{key}={value}")

    if generating:
        topic = payload.get("topic")
        if type(topic) is not int or not 0 <= topic < 4:
            raise ValueError("Unknown phrase topic.")
        arguments.extend((f"topic={topic}", f"seed={getrandbits(32)}"))
    elif engine != "espeak":
        controls(payload.get("controls", {}), "")
    elif mode != "free" or payload.get("phones"):
        raise ValueError("eSpeak NG uses Free mode and phrase controls.")
    if mode == "rhythm":
        controls(payload.get("rhythm", {}), "rhythm.")
    if generating:
        return engine, mode, text.encode("utf-8"), arguments
    overrides = payload.get("phones", {})
    if not isinstance(overrides, dict) or len(overrides) > 256:
        raise ValueError("Invalid phoneme overrides.")
    for index, values in overrides.items():
        if not re.fullmatch(r"0|[1-9][0-9]{0,2}", index):
            raise ValueError("Invalid phoneme index.")
        controls(values, f"phone.{index}.")
    return engine, mode, text.encode("utf-8"), arguments


def handler_for(renderer, resources, schema, processing):
    class Handler(BaseHTTPRequestHandler):
        def send_bytes(self, status, content_type, body, headers=None):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Security-Policy",
                             "default-src 'self'; media-src blob:; object-src 'none'; frame-ancestors 'none'")
            for key, value in (headers or {}).items():
                self.send_header(key, value)
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def error(self, status, message):
            self.send_bytes(status, "application/json", json.dumps({"error": message}).encode())

        def local_request(self):
            hosts = {f"127.0.0.1:{self.server.server_port}", f"localhost:{self.server.server_port}"}
            origin = self.headers.get("Origin")
            if self.headers.get("Host") not in hosts or (
                origin and origin not in {f"http://{host}" for host in hosts}
            ):
                self.error(403, "Use the voice lab's loopback address.")
                return False
            return True

        def do_GET(self):
            if not self.local_request():
                return
            path = urlsplit(self.path).path
            if path == "/api/schema":
                self.send_bytes(200, "application/json", schema)
                return
            assets = {
                "/": ("index.html", "text/html"),
                "/lab.js": ("lab.js", "text/javascript"),
                "/lab.css": ("lab.css", "text/css"),
            }
            if path not in assets:
                self.error(404, "Unknown path.")
                return
            name, mime = assets[path]
            self.send_bytes(200, f"{mime}; charset=utf-8", (ROOT / name).read_bytes())

        def do_POST(self):
            if not self.local_request():
                return
            commands = {"/api/render": "render", "/api/phones": "phones", "/api/generate": "generate"}
            command = commands.get(self.path)
            if command is None:
                self.error(404, "Unknown path.")
                return
            if self.headers.get_content_type() != "application/json":
                self.error(415, "Expected application/json.")
                return
            try:
                size = int(self.headers.get("Content-Length", "0"))
                if not 0 < size <= MAX_BODY:
                    raise ValueError("Request body must be between 1 byte and 64 KiB.")
                payload = json.loads(self.rfile.read(size))
                engine, mode, text, arguments = render_arguments(payload, generating=command == "generate")
                stages = []
                speech_values = {}
                paired = False
                if command == "render":
                    dsp = payload.get("dsp", [])
                    if isinstance(dsp, dict):
                        dsp = [dsp]
                    if not isinstance(dsp, list):
                        raise ValueError("Invalid DSP configuration.")
                    for stage in dsp:
                        if not isinstance(stage, dict) or not isinstance(stage.get("effect"), str):
                            raise ValueError("Invalid DSP stage.")
                        effect = stage["effect"]
                        if effect not in processing.effects:
                            raise ValueError("Unknown DSP effect.")
                        values = processing.values(processing.effects[effect], stage.get("controls", {}))
                        enabled = stage.get("enabled", True)
                        if type(enabled) is not bool:
                            raise ValueError("Invalid DSP stage enabled flag.")
                        if enabled and effect != "none":
                            stages.append((effect, values))
                    paired = payload.get("includeDry") is True and bool(stages)
                    if engine == "espeak":
                        speech_values = processing.values(processing.speech, payload.get("controls", {}))
                if command == "phones" and engine == "espeak":
                    raise ValueError("eSpeak NG does not expose phoneme overrides.")
            except (ValueError, OverflowError) as error:
                self.error(400, str(error))
                return

            if not RENDER_SLOTS.acquire(blocking=False):
                self.error(503, "Render slots are busy. Try again.")
                return
            try:
                started = perf_counter()
                if command == "render" and engine == "espeak":
                    dry = processing.synthesize(text, speech_values)
                    milliseconds = (perf_counter() - started) * 1000
                else:
                    # Phrase generation is independent of the selected Free-mode voice.
                    native_engine = "formant" if engine == "espeak" else engine
                    result = subprocess.run(
                        [renderer, command, native_engine, mode, resources,
                         *(arguments if command != "phones" else [])],
                        input=text, capture_output=True, timeout=15, check=False,
                    )
                    diagnostics = result.stderr.decode(errors="replace").strip()
                    if result.returncode:
                        raise ValueError(diagnostics[-1000:] or f"Renderer exited with status {result.returncode}.")
                    if command in ("phones", "generate"):
                        self.send_bytes(200, "application/json", result.stdout)
                        return
                    metric = re.search(r"^render_ms=(\d+\.\d+)$", diagnostics, re.MULTILINE)
                    if not result.stdout.startswith(b"RIFF") or metric is None:
                        raise ValueError("Renderer returned an invalid response.")
                    dry = result.stdout
                    milliseconds = float(metric[1])

                dsp_started = perf_counter()
                wet = dry
                for effect, values in stages:
                    wet = processing.apply(wet, effect, values)
                dsp_ms = (perf_counter() - dsp_started) * 1000 if stages else 0
                body = wet + dry if paired else wet
                headers = {"X-Render-Ms": f"{milliseconds + dsp_ms:.3f}", "X-DSP-Ms": f"{dsp_ms:.3f}"}
                if paired:
                    headers["X-Wet-Bytes"] = str(len(wet))
                self.send_bytes(200, "application/octet-stream" if paired else "audio/wav", body, headers)
            except subprocess.TimeoutExpired:
                self.error(504, "Audio render timed out.")
            except OSError:
                self.error(500, "Could not start a local audio dependency.")
            except (ValueError, wave.Error) as error:
                self.error(422, str(error))
            finally:
                RENDER_SLOTS.release()

    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer")
    parser.add_argument("resources")
    parser.add_argument("--port", type=int, default=8765)
    options = parser.parse_args()
    processing = Processing(Path(options.renderer).resolve().with_name("dsp"))
    schema = json.loads(subprocess.check_output([options.renderer, "schema"], timeout=15))
    schema.update(espeak=processing.speech, dsp=processing.effects)
    schema = json.dumps(schema).encode()
    with ThreadingHTTPServer(("127.0.0.1", options.port),
                             handler_for(options.renderer, options.resources, schema, processing)) as server:
        print(f"Voice Lab · http://127.0.0.1:{server.server_port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
