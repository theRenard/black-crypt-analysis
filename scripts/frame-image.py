#!/usr/bin/env python3
"""Decode two EHB screens (frame-ours.bin, frame-puae.bin: 6 planes of 8000
bytes) and write a side-by-side PNG, with differing pixels in red in the third panel.

Usage: python3 scripts/frame-image.py ENGINE_DIR SESSION_DIR OUT.png

The palette comes from the checkpoint's active copper list (see check-ehb.py).
"""
import importlib.util
import sys
from pathlib import Path

from PIL import Image

spec = importlib.util.spec_from_file_location("ehb", Path(__file__).with_name("check-ehb.py"))
ehb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ehb)
W, H = ehb.W, ehb.H


def decode(planes_blob, palette):
    pixels = []
    for y in range(H):
        for x in range(W):
            index = 0
            for n in range(6):
                byte = planes_blob[n * 8000 + y * 40 + (x >> 3)]
                index |= ((byte >> (7 - (x & 7))) & 1) << n
            r, g, b = (v * 17 for v in palette[index & 31])
            if index & 32:
                r, g, b = r >> 1, g >> 1, b >> 1
            pixels.append((r, g, b))
    return pixels


def main():
    engine, session, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    ram = (session / "memory-000000-200000.bin").read_bytes()
    palette = ehb.palette_rgb(ehb.copper_moves(ram, 0x56EE4))
    ours = decode((engine / "frame-ours.bin").read_bytes(), palette)
    ref = decode((engine / "frame-puae.bin").read_bytes(), palette)
    image = Image.new("RGB", (W * 3, H))
    image.putdata([p for y in range(H) for p in ours[y * W:(y + 1) * W] + ref[y * W:(y + 1) * W] +
                   [(255, 0, 0) if ours[y * W + x] != ref[y * W + x] else (0, 0, 0) for x in range(W)]])
    image = image.resize((W * 3 * 2, H * 2), Image.NEAREST)
    image.save(out)
    print(sum(1 for a, b in zip(ours, ref) if a != b), "differing pixels out of", W * H)


if __name__ == "__main__":
    main()
