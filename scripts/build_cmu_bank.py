#!/usr/bin/env python3
"""Build a compact mono PCM16/16k diphone bank from CMU ARCTIC labels.

Usage: python3 scripts/build_cmu_bank.py CORPUS_DIR OUTPUT.bin
The upstream COPYING notice must accompany any redistribution.
"""
import argparse
import collections
import pathlib
import struct
import wave

HEADER = struct.Struct('<4sII')
RECORD = struct.Struct('<4s4sII')

def labels(path):
    previous = 0.0
    rows = []
    for line in path.read_text(errors='replace').splitlines():
        parts = line.split()
        if len(parts) != 3:
            continue
        try:
            end = float(parts[0])
        except ValueError:
            continue
        if end < previous:
            raise ValueError(f'non-monotonic label in {path}')
        rows.append((previous, end, parts[2]))
        previous = end
    return rows

def name(value):
    raw = value.encode('ascii')
    if not raw or len(raw) > 3:
        raise ValueError(f'unsupported phone: {value}')
    return raw.ljust(4, b'\0')

def build(root, output):
    pairs = collections.defaultdict(list)
    for lab in sorted((root / 'lab').glob('*.lab')):
        rows = labels(lab)
        for left, right in zip(rows, rows[1:]):
            if left[2] == right[2] == 'pau':
                continue
            ld, rd = left[1] - left[0], right[1] - right[0]
            if .025 <= ld <= .28 and .025 <= rd <= .28:
                start = (left[0] + left[1]) / 2
                end = (right[0] + right[1]) / 2
                score = abs(ld - .10) + abs(rd - .10)
                pairs[(left[2], right[2])].append((score, lab.stem, start, end))
    if not pairs:
        raise ValueError('no diphones found; expected lab/ and wav/ corpus directories')
    records, chunks = [], []
    offset = 0
    for (first, second), choices in sorted(pairs.items()):
        _, stem, start, end = min(choices)
        with wave.open(str(root / 'wav' / (stem + '.wav')), 'rb') as wav:
            if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) != (16000, 1, 2):
                raise ValueError(f'unexpected audio format: {stem}')
            start_frame, end_frame = round(start * 16000), round(end * 16000)
            if end_frame > wav.getnframes() or start_frame >= end_frame:
                raise ValueError(f'invalid label bounds: {stem}')
            wav.setpos(start_frame)
            data = wav.readframes(end_frame - start_frame)
        records.append(RECORD.pack(name(first), name(second), offset, len(data)//2))
        chunks.append(data)
        offset += len(data)
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open('wb') as f:
        f.write(HEADER.pack(b'VXD1', 16000, len(records)))
        f.writelines(records)
        f.writelines(chunks)
    print(f'{len(records)} pairs, {offset} PCM bytes, {output.stat().st_size} bytes total')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('corpus', type=pathlib.Path)
    parser.add_argument('output', type=pathlib.Path)
    args = parser.parse_args()
    build(args.corpus, args.output)
