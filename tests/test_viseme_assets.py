import json
import os
import pathlib
import struct
import unittest
import zlib


def png_bitmap(path):
    raw = path.read_bytes()
    assert raw[:8] == b"\x89PNG\r\n\x1a\n"
    width, height, depth, color, comp, filt, interlace = struct.unpack(">IIBBBBB", raw[16:29])
    assert (width, height, depth, color, comp, filt, interlace) == (128, 64, 1, 0, 0, 0, 0)
    chunks, pos = [], 8
    while pos < len(raw):
        length = struct.unpack(">I", raw[pos:pos + 4])[0]
        kind = raw[pos + 4:pos + 8]
        data = raw[pos + 8:pos + 8 + length]
        if kind == b"IDAT": chunks.append(data)
        pos += length + 12
        if kind == b"IEND": break
    packed = zlib.decompress(b"".join(chunks))
    stride = 16
    rows, previous = [], bytearray(stride)
    offset = 0
    for _ in range(height):
        mode = packed[offset]
        scan = bytearray(packed[offset + 1:offset + 1 + stride]); offset += stride + 1
        for i in range(stride):
            a = scan[i - 1] if i else 0
            b = previous[i]
            c = previous[i - 1] if i else 0
            if mode == 1: scan[i] = (scan[i] + a) & 255
            elif mode == 2: scan[i] = (scan[i] + b) & 255
            elif mode == 3: scan[i] = (scan[i] + ((a + b) // 2)) & 255
            elif mode == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                scan[i] = (scan[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
            else: assert mode == 0
        rows.append(scan); previous = scan
    pixels = [[(row[x // 8] >> (7 - x % 8)) & 1 for x in range(width)] for row in rows]
    page_major = bytes(sum(pixels[page * 8 + bit][x] << bit for bit in range(8))
                       for page in range(8) for x in range(width))
    return page_major


class VisemeAssetsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = os.environ.get("VOX_CHARACTER_ASSET_DIR")
        if not root:
            raise unittest.SkipTest("set VOX_CHARACTER_ASSET_DIR to the supplied character asset directory")
        cls.root = pathlib.Path(root)
        cls.manifest = json.loads((cls.root / "manifest.json").read_text())

    def test_packed_assets_reconstruct_reference_frames(self):
        for engine, meta in self.manifest["engines"].items():
            with self.subTest(engine=engine):
                base = (self.root / engine / meta["base"]).read_bytes()
                self.assertEqual(len(base), 1024)
                self.assertEqual(base, png_bitmap(self.root / engine / "closed.png"))
                x, width = meta["x"], meta["width"]
                start, pages = meta["start_page"], meta["page_count"]
                self.assertEqual(width * pages, meta["bytes_per_patch"])
                for pose in ("wide_open", "spread", "rounded", "teeth"):
                    patch = (self.root / engine / f"{pose}_patch.bin").read_bytes()
                    self.assertEqual(len(patch), width * pages)
                    rebuilt = bytearray(base)
                    for page in range(pages):
                        begin = (start + page) * 128 + x
                        rebuilt[begin:begin + width] = patch[page * width:(page + 1) * width]
                    self.assertEqual(bytes(rebuilt), png_bitmap(self.root / engine / f"{pose}.png"))
                closed_patch = (self.root / engine / "closed_patch.bin").read_bytes()
                self.assertEqual(len(closed_patch), width * pages)
                self.assertEqual(closed_patch, b"".join(
                    base[(start + page) * 128 + x:(start + page) * 128 + x + width]
                    for page in range(pages)))
