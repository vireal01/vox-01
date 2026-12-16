#!/usr/bin/env python3
"""Retrieve the latest ESP32 recording over the VOX-01 serial console."""

import argparse
import base64
import io
from pathlib import Path
import struct
import time
import wave

MAX_WAV_BYTES = 44 + 10 * 16_000 * 2
PREFIX = b"VOXWAV "


def receive_wav(port, timeout=120):
    deadline = time.monotonic() + timeout
    expected = None
    data = bytearray()

    while time.monotonic() < deadline:
        line = port.readline(320).rstrip(b"\r\n")
        if not line.startswith(PREFIX):
            continue

        message = line[len(PREFIX):]
        if message.startswith(b"ERROR "):
            raise ValueError(f"Device: {message[6:].decode('ascii', errors='replace')}")
        if message.startswith(b"BEGIN "):
            if expected is not None:
                raise ValueError("Unexpected second WAV header")
            expected = int(message[6:])
            if not 44 < expected <= MAX_WAV_BYTES:
                raise ValueError("Invalid WAV length")
            continue
        if expected is None:
            continue
        if message.startswith(b"DATA "):
            chunk = base64.b64decode(message[5:], validate=True)
            if not chunk or len(data) + len(chunk) > expected:
                raise ValueError("Invalid WAV data length")
            data.extend(chunk)
        elif message == b"END":
            if len(data) != expected or data[:4] != b"RIFF":
                raise ValueError("Incomplete WAV")
            if struct.unpack_from("<I", data, 4)[0] + 8 != expected:
                raise ValueError("Invalid RIFF length")
            with wave.open(io.BytesIO(data), "rb") as wav:
                if wav.getnchannels() != 1 or wav.getsampwidth() != 2:
                    raise ValueError("Expected mono PCM16")
                count = wav.getnframes()
                if not count or len(wav.readframes(count)) != 2 * count:
                    raise ValueError("Incomplete PCM data")
            return bytes(data)
        else:
            raise ValueError("Unknown WAV response")

    raise TimeoutError("No complete VOX-01 WAV received. Check the port and render a phrase first.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="USB serial port, e.g. /dev/cu.usbmodem123")
    parser.add_argument("output", type=Path, help="Path for a new WAV file")
    args = parser.parse_args()

    try:
        import serial
    except ImportError:
        parser.exit(1, "Install pyserial with python3 -m pip install pyserial.\n")

    try:
        if args.output.exists():
            raise FileExistsError(f"Output already exists: {args.output}")
        with serial.Serial(baudrate=115200, timeout=1, write_timeout=2) as port:
            port.port = args.port
            port.dtr = False
            port.rts = False
            port.open()
            port.reset_input_buffer()
            port.write(b"VOX_GET_WAV\n")
            data = receive_wav(port)
        with args.output.open("xb") as out:
            out.write(data)
    except (OSError, ValueError, EOFError, wave.Error) as err:
        parser.exit(1, f"{err}\n")
    print(f"Saved {len(data)} bytes to {args.output}")


if __name__ == "__main__":
    main()
