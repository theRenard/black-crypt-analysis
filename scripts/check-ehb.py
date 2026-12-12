#!/usr/bin/env python3
"""Verifica che lo schermo del checkpoint sia EHB e che i 6 bitplane in RAM
producano lo stesso frame di PUAE.

Uso:
  python3 scripts/check-ehb.py DIR_SESSIONE

DIR_SESSIONE contiene l'output di `scripts/reference.py session ... --memory
0:0x200000` (memory-000000-200000.bin e session.png). Lo script cerca nella
chip RAM le copper list con BPLCON0 = $6200, ne legge palette e puntatori ai
bitplane, decodifica 320x200 in EHB e confronta con il ritaglio del frame.
"""
import struct
import sys
import zlib
from pathlib import Path

W, H = 320, 200
# Posizione dell'area 320x200 nel frame di PUAE (720x287, pixel doppi in orizzontale).
CROP_X, CROP_Y = 40, 14


def read_png_rgb(path):
    data = path.read_bytes()
    pos, idat, width, height = 8, b"", 0, 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height = struct.unpack(">II", body[:8])
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 3
    rows, prev = [], bytearray(stride)
    for y in range(height):
        base = y * (stride + 1)
        if raw[base] != 0:
            raise SystemExit("PNG con filtro non previsto: usa il PNG di reference.py")
        prev = raw[base + 1:base + 1 + stride]
        rows.append(prev)
    return width, height, rows


def copper_moves(ram, start):
    """Esegue la copper list in modo statico: restituisce {registro: valore}."""
    regs, pos = {}, start
    while pos + 4 <= len(ram):
        first, second = struct.unpack_from(">HH", ram, pos)
        pos += 4
        if first == 0xFFFF and second == 0xFFFE:
            break
        if first & 1:  # WAIT/SKIP: ignorati
            continue
        regs.setdefault(first, second)  # vale la prima scrittura: lo stato a inizio frame
    return regs


def find_lists(ram):
    """Indirizzi di inizio delle copper list che contengono BPLCON0 = $6200."""
    found = set()
    needle = bytes.fromhex("01006200")
    i = -1
    while True:
        i = ram.find(needle, i + 1)
        if i < 0:
            return sorted(found)
        s = i
        while s >= 4 and i - s < 0x400:
            first = struct.unpack_from(">H", ram, s - 4)[0]
            if first == 0xFFFF or (first >= 0x200 and not first & 1):
                break
            s -= 4
        for k in range(s, i, 4):  # la lista vera comincia dalla scrittura di DMACON
            if struct.unpack_from(">H", ram, k)[0] == 0x96:
                s = k
                break
        found.add(s)


def palette_rgb(regs):
    base = []
    for n in range(32):
        v = regs.get(0x180 + 2 * n, 0)
        base.append(((v >> 8) & 15, (v >> 4) & 15, v & 15))
    return base


def decode(ram, regs):
    planes = []
    for n in range(6):
        hi = regs.get(0xE0 + 4 * n)
        lo = regs.get(0xE2 + 4 * n)
        if hi is None or lo is None:
            return None
        ptr = (hi << 16) | lo
        if ptr + H * 40 > len(ram):
            return None
        planes.append(ptr)
    pal = palette_rgb(regs)
    rows = []
    for y in range(H):
        row = []
        for x in range(W):
            idx = 0
            for n, ptr in enumerate(planes):
                byte = ram[ptr + y * 40 + (x >> 3)]
                idx |= ((byte >> (7 - (x & 7))) & 1) << n
            r, g, b = (v * 17 for v in pal[idx & 31])
            if idx & 32:  # half-bright: PUAE dimezza il valore a 8 bit
                r, g, b = r >> 1, g >> 1, b >> 1
            row.append((r, g, b))
        rows.append(row)
    return planes, rows


def main():
    session = Path(sys.argv[1])
    ram = (session / "memory-000000-200000.bin").read_bytes()
    width, _height, frame = read_png_rgb(session / "session.png")
    reference = []
    for y in range(H):
        row = frame[CROP_Y + y]
        reference.append([tuple(row[(CROP_X + 2 * x) * 3:(CROP_X + 2 * x) * 3 + 3]) for x in range(W)])
    for start in find_lists(ram):
        regs = copper_moves(ram, start)
        decoded = decode(ram, regs)
        label = f"copper ${start:06x}: BPLCON0=${regs.get(0x100, 0):04x}"
        if decoded is None:
            print(label, "senza 6 puntatori validi ai plane")
            continue
        planes, rows = decoded
        same = sum(1 for y in range(H) for x in range(W) if rows[y][x] == reference[y][x])
        colors = sum(1 for n in range(32) if 0x180 + 2 * n in regs)
        print(f"{label}, colori {colors}/32, plane {[hex(p) for p in planes]}, "
              f"pixel uguali {same}/{W * H} ({100 * same / (W * H):.2f}%)")


if __name__ == "__main__":
    main()
