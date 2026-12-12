#!/usr/bin/env python3
"""Confronta l'immagine del motore (inputs/bootstrap/relocated.bin, base $21000)
con la memoria di PUAE nel checkpoint del dungeon.

Uso:
  python3 scripts/compare-engine.py DIR_SESSIONE

DIR_SESSIONE contiene memory-000000-200000.bin, prodotto da
`scripts/reference.py session ... --load-state inputs/checkpoints/dungeon.state
--memory 0:0x200000` (vedi docs/engine-layout.md).
"""
import sys
from pathlib import Path

PROBE_BASE = 0x21000
C_END, TEXT_END = 0x3B710, 0x3EAE4  # confini delle tre regioni (docs/engine-layout.md)


def main():
    ram = (Path(sys.argv[1]) / "memory-000000-200000.bin").read_bytes()
    image = Path("inputs/bootstrap/relocated.bin").read_bytes()
    # 1. Dove sta il motore in PUAE: cerca un frammento lontano dall'inizio,
    #    dove le rilocazioni sono rare.
    probe = image[0x20000:0x20030]
    hit = ram.find(probe)
    if hit < 0 or ram.find(probe, hit + 1) >= 0:
        raise SystemExit("Base del motore non trovata o ambigua")
    base = hit - 0x20000
    delta = base - PROBE_BASE
    live = ram[base:base + len(image)]
    # 2. Differenze spiegate da rilocazioni a 32 bit (indirizzo + delta).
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
    # Patch dello slave: word di estensione 0x08 -> 0x00 dentro il C.
    patched = [i for i in c_code if image[i] == 0x08 and live[i] == 0x00]
    print(f"base del motore in PUAE: ${base:06x} (probe ${PROBE_BASE:06x}, delta ${delta:x})")
    print(f"byte uguali: {len(image) - len(different)}/{len(image)} "
          f"({100 * (len(image) - len(different)) / len(image):.2f}%)")
    print(f"differenze spiegate da rilocazioni: {len(relocated)} byte")
    print(f"altre differenze nel C: {len(c_code)} byte, di cui {len(patched)} "
          "con schema 0x08 -> 0x00 (probabili patch)")
    print(f"altre differenze nei testi: {len(text)} byte")
    print(f"altre differenze nell'assembly: {len(asm)} byte (probabilmente dati scritti a runtime)")


if __name__ == "__main__":
    main()
