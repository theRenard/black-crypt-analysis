#!/usr/bin/env python3
"""Derive from the frontiers reported by `arek recomp` the arguments needed to
continue translating the engine: switch tables and library calls.

Usage:
  python3 scripts/engine-flow.py IMAGE FRONTIERS.json OUT_ARGS.txt

Writes three lines to OUT_ARGS.txt: `--indirect ...`, `--dynamic ...`,
`--stub ...`, to be passed to `arek recomp`. Compiler-generated switches have
the form

    cmpi.w #N,d0 ; bcc/bhi default ; add.w d0,d0
    move.w TABELLA(pc,d0),d0 ; jmp BASE(pc,d0)

or, with the table reached through `lea TABELLA(pc),a0 ; move.w (0,a0,d0),d0`.

where each word of the table is an offset from BASE (the address of the jmp's
extension word).
"""
import json
import re
import struct
import sys
from pathlib import Path


def s16(value):
    return value - 0x10000 if value & 0x8000 else value


def switch_targets(ram, site):
    """Targets of a `jmp d(pc,d0)` at `site`, or None."""
    base = site + 2
    # Search backwards for `move.w d(pc,d0),d0` (303b 0xxx) e `cmpi.w #N,d0` (0c40).
    table = count = None
    for back in range(2, 40, 2):
        word = struct.unpack_from(">H", ram, site - back)[0]
        if word == 0x303B and table is None:
            ext = struct.unpack_from(">H", ram, site - back + 2)[0]
            if ext & 0xF000 == 0 and ext & 0x0800 == 0:  # d0.w, 8-bit displacement
                table = site - back + 2 + (ext & 0xFF if ext & 0xFF < 0x80 else (ext & 0xFF) - 0x100)
        if word == 0x41FA and table is None:  # lea d(pc),a0 ; move.w (0,a0,d0),d0
            if struct.unpack_from(">HH", ram, site - back + 4)[0:2] == (0x3030, 0x0000):
                table = site - back + 2 + s16(struct.unpack_from(">H", ram, site - back + 2)[0])
        if word == 0x0C40 and count is None:
            count = struct.unpack_from(">H", ram, site - back + 2)[0]
            branch = struct.unpack_from(">H", ram, site - back + 4)[0]
            if branch >> 8 == 0x62:  # bhi: d0 > N goes to default, so there are N+1 entries
                count += 1
    if table is None or count is None:
        return None
    return sorted({base + s16(struct.unpack_from(">H", ram, table + 2 * k)[0]) for k in range(count)})


def main():
    ram = Path(sys.argv[1]).read_bytes()
    frontiers = json.loads(Path(sys.argv[2]).read_text())["frontiers"]
    indirect, dynamic, stubs, unresolved = [], [], set(), []
    # Merge what was found in previous passes (the output file, if it exists).
    previous = Path(sys.argv[3])
    if previous.exists():
        lines = previous.read_text().splitlines()
        indirect = lines[0].split()[1:]
        dynamic = lines[1].split()[1:]
        stubs = {int(t.split(":")[1]) for t in lines[2].split()[1:]}
    for item in frontiers:
        site = int(item["site"], 16)
        why = item["why"]
        library = re.fullmatch(r"jsr \((-\d+),a6\)", why)
        if library:
            stubs.add(int(library.group(1)))
        elif why.startswith("jmp $") and "(pc,d0)" in why:
            targets = switch_targets(ram, site)
            if targets:
                indirect = [i for i in indirect if not i.startswith(f"{site:x}=")]
                indirect.append(f"{site:x}=" + ",".join(f"{t:x}" for t in targets))
            else:
                unresolved.append((site, why))
        elif why in ("jsr (a0)", "jmp (a0)", "jsr (0,a0,d0)"):
            if f"{site:x}" not in dynamic:
                dynamic.append(f"{site:x}")
        else:
            unresolved.append((site, why))
    out = [
        "--indirect " + " ".join(indirect),
        "--dynamic " + " ".join(dynamic),
        "--stub " + " ".join(f"a6:{d}:lib_m{-d}" for d in sorted(stubs, reverse=True)),
    ]
    Path(sys.argv[3]).write_text("\n".join(out) + "\n")
    print(f"switches resolved: {len(indirect)}, dynamic calls: {len(dynamic)}, "
          f"library stubs: {len(stubs)}, unresolved: {len(unresolved)}")
    for site, why in unresolved:
        print(f"  unresolved ${site:06x}: {why}")


if __name__ == "__main__":
    main()
