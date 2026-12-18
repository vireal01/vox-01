#!/usr/bin/env python3
"""Import validated packed VOX character frames into a deterministic C++ header."""

import json
import pathlib
import sys


POSES = ("wide_open", "spread", "rounded", "teeth")


def emit(root: pathlib.Path, output: pathlib.Path) -> None:
    manifest = json.loads((root / "manifest.json").read_text())
    lines = ["#pragma once", "#include <array>", "#include <cstdint>",
             "namespace oled { namespace viseme_art {"]
    for engine, meta in manifest["engines"].items():
        width, pages = meta["width"], meta["page_count"]
        patch_size = meta["bytes_per_patch"]
        if width * pages != patch_size:
            raise ValueError(f"bad patch geometry for {engine}")
        base = (root / engine / meta["base"]).read_bytes()
        if len(base) != 1024:
            raise ValueError(f"{engine} closed frame must be 1024 bytes")
        lines.append(f"inline constexpr std::array<std::uint8_t, 1024> {engine}_base{{{{")
        lines.append(",".join(map(str, base)) + "}};")
        for pose in POSES:
            data = (root / engine / f"{pose}_patch.bin").read_bytes()
            if len(data) != patch_size:
                raise ValueError(f"bad {engine}/{pose} patch length")
            lines.append(f"inline constexpr std::array<std::uint8_t, {patch_size}> {engine}_{pose}{{{{")
            lines.append(",".join(map(str, data)) + "}};")
    lines.append("}} // namespace oled::viseme_art")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: import_visemes.py ASSET_DIRECTORY OUTPUT_HEADER")
    emit(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]))
