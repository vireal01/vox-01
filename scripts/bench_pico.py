#!/usr/bin/env python3
"""Collect one cold and five warm Pico benchmark renders over USB."""
import argparse
import csv
from pathlib import Path
import time

import serial

from fetch_wav import receive_wav


class LoggedPort:
    def __init__(self, port):
        self.port = port
        self.timing = None

    def readline(self, size):
        line = self.port.readline(size)
        if line.startswith(b'VOXPICO '):
            self.timing = [int(value) for value in line.split()[1:]]
            if len(self.timing) != 6:
                raise ValueError(f"Unexpected benchmark timing: {line!r}")
        elif line and not line.startswith(b'VOXWAV '):
            print(line.decode(errors='replace').strip(), flush=True)
        return line


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    output = args.output
    output.mkdir()
    with serial.Serial(baudrate=115200, timeout=1, write_timeout=2) as port:
        port.port = args.port
        port.dtr = False
        port.rts = False
        port.open()
        reader = LoggedPort(port)
        with (output / "timing.csv").open("w") as timings:
            rows = csv.writer(timings)
            rows.writerow(("run", "queue_us", "first_pcm_us", "pcm_span_us", "tail_us", "total_us", "handoff_us"))
            for run in range(6):
                reader.timing = None
                port.write(b"\nVOX_GET_WAV pico\n")
                port.flush()
                wav = receive_wav(reader, response_timeout=25)
                if reader.timing is None:
                    raise RuntimeError("Missing ESP32 timing")
                (output / f"{run}.wav").write_bytes(wav)
                rows.writerow((run, *reader.timing))
                timings.flush()
                print(run, reader.timing, len(wav), flush=True)
                time.sleep(0.71 + run * 0.013)


if __name__ == "__main__":
    main()
