#!/usr/bin/env python3
"""Compare the engine image (inputs/bootstrap/relocated.bin, base $21000)
with PUAE's memory in the dungeon checkpoint.

Usage:
  python3 scripts/compare-engine.py SESSION_DIR

SESSION_DIR holds memory-000000-200000.bin, produced by
`scripts/reference.py session ... --load-state inputs/checkpoints/dungeon.state
--memory 0:0x200000` (see docs/engine-layout.md).
"""
import sys
from pathlib import Path

PROBE_BASE = 0x21000
C_END, TEXT_END = 0x3B710, 0x3EAE4  # boundaries of the three regions (docs/engine-layout.md)


def main():
    ram = (Path(sys.argv[1]) / "memory-000000-200000.bin").read_bytes()
    image = Path("inputs/bootstrap/relocated.bin").read_bytes()
    # 1. Where the engine sits in PUAE: look for a fragment far from the start,
    #    where relocations are rare.
    probe = image[0x20000:0x20030]
    hit = ram.find(probe)
    if hit < 0 or ram.find(probe, hit + 1) >= 0:
        raise SystemExit("Engine base not found or ambiguous")
    base = hit - 0x20000
    delta = base - PROBE_BASE
    live = ram[base:base + len(image)]
    # 2. Differences explained by 32-bit relocations (address + delta).
    relocated = set()
    for i in range(0, len(image) - 3, 2):
        a = int.from_bytes(image[i:i + 4], "big")
        b = int.from_bytes(live[i:i + 4], "big")
        if a != b and b - a == delta:
            relocated.update(range(i, i + 4))
    different = [i for i in range(len(image)) if live[i] != image[i]]
    rest = [i for i in different if i not in relocated]
    c_code = [i for i in rest if PROBE_BASE + i < C_END]
    text = [i for i in rest if C_END <= PROBE_BASE + i < TEXT_END]
    asm = [i for i in rest if PROBE_BASE + i >= TEXT_END]
    # Slave patch: extension word 0x08 -> 0x00 inside the C code.
    patched = [i for i in c_code if image[i] == 0x08 and live[i] == 0x00]
    print(f"engine base in PUAE: ${base:06x} (probe ${PROBE_BASE:06x}, delta ${delta:x})")
    print(f"matching bytes: {len(image) - len(different)}/{len(image)} "
          f"({100 * (len(image) - len(different)) / len(image):.2f}%)")
    print(f"differences explained by relocations: {len(relocated)} bytes")
    print(f"other differences in the C code: {len(c_code)} bytes, of which {len(patched)} "
          "match the 0x08 -> 0x00 pattern (probable patches)")
    print(f"other differences in the texts: {len(text)} bytes")
    print(f"other differences in the assembly: {len(asm)} bytes (probably data written at runtime)")


if __name__ == "__main__":
    main()
