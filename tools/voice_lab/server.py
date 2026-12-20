"""Serve the desktop voice lab on IPv4 loopback and run its native CLI."""

import argparse
import json
import math
from pathlib import Path
import re
from random import getrandbits
import subprocess
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import BoundedSemaphore
from urllib.parse import urlsplit


ROOT = Path(__file__).resolve().parent
ENGINES = {"formant", "psola", "pico", "phoneme", "diphone", "diphone-original"}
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
    else:
        controls(payload.get("controls", {}), "")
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


def handler_for(renderer, resources, schema):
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
            except (ValueError, OverflowError) as error:
                self.error(400, str(error))
                return

            if not RENDER_SLOTS.acquire(blocking=False):
                self.error(503, "Render slots are busy. Try again.")
                return
            try:
                result = subprocess.run(
                    [renderer, command, engine, mode, resources, *(arguments if command != "phones" else [])],
                    input=text, capture_output=True, timeout=15, check=False,
                )
            except subprocess.TimeoutExpired:
                self.error(504, "Native render timed out.")
                return
            except OSError:
                self.error(500, "Could not start the native renderer.")
                return
            finally:
                RENDER_SLOTS.release()

            diagnostics = result.stderr.decode(errors="replace").strip()
            if result.returncode:
                self.error(422, diagnostics[-1000:] or f"Renderer exited with status {result.returncode}.")
                return
            if command in ("phones", "generate"):
                self.send_bytes(200, "application/json", result.stdout)
                return
            metric = re.search(r"^render_ms=(\d+\.\d+)$", diagnostics, re.MULTILINE)
            if not result.stdout.startswith(b"RIFF") or metric is None:
                self.error(500, "Renderer returned an invalid response.")
                return
            self.send_bytes(200, "audio/wav", result.stdout, {"X-Render-Ms": metric[1]})

    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer")
    parser.add_argument("resources")
    parser.add_argument("--port", type=int, default=8765)
    options = parser.parse_args()
    schema = subprocess.check_output([options.renderer, "schema"], timeout=15)
    with ThreadingHTTPServer(("127.0.0.1", options.port),
                             handler_for(options.renderer, options.resources, schema)) as server:
        print(f"Voice Lab · http://127.0.0.1:{server.server_port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
