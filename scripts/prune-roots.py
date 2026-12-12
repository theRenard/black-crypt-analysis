#!/usr/bin/env python3
"""Remove from the entry points those that are not real functions.

The translator produces one C function per entry point. Many "entries" found
by `arek roots` are actually case labels of a switch inside another function:
translated separately they duplicate the code (in the engine they were 45% of the lines).

An entry is removed if all of the following hold:
  1. its label already lies inside another translated function;
  2. no other function calls it directly;
  3. nobody uses it as a pointer: neither a 32-bit absolute address in the image, nor a
     `pea` / `lea d16(pc)` that computes it.

usage: prune-roots.py engine.c ram.bin roots.txt NEW.txt LO HI
"""
import collections
import re
import sys

engine_c, ram_path, roots_path, out_path = sys.argv[1:5]
lo, hi = int(sys.argv[5], 0), int(sys.argv[6], 0)

ram = open(ram_path, "rb").read()
roots = [int(x, 16) for x in open(roots_path).read().split()]

labels = collections.defaultdict(set)      # function -> addresses of its instructions
callers = collections.defaultdict(set)     # function -> direct callers (other functions)
current = None
head = re.compile(r"^void (f_[0-9a-f]{6})\(M68 \*m\) \{")
for line in open(engine_c):
    line = line.rstrip("\n")
    m = head.match(line)
    if m:
        current = m.group(1)
        continue
    if current is None:
        continue
    if line == "}":
        current = None
        continue
    m = re.match(r"^L([0-9a-f]{6}):", line)
    if m:
        labels[current].add(m.group(1))
    for callee in re.findall(r"\b(f_[0-9a-f]{6})\(m\)", line):
        if callee != current:
            callers[callee].add(current)

owners = collections.defaultdict(set)
for func, addrs in labels.items():
    for a in addrs:
        owners[a].add(func)

# Addresses used as pointers. A 32-bit value in the code counts only if it is a real operand
# (after absolute jsr/jmp/pea/lea or a move.l #imm) or is part of a table of
# code pointers; code words that merely happen to read as an address do not.
def word(a):
    return int.from_bytes(ram[a:a + 2], "big")


def long_(a):
    return int.from_bytes(ram[a:a + 4], "big")


def is_code(v):
    return lo <= v < hi and v % 2 == 0


pointed = set()
for a in range(lo, hi - 5, 2):
    op = word(a)
    abs_operand = (op in (0x4eb9, 0x4ef9, 0x4879) or (op & 0xf1ff) == 0x41f9
                   or (op & 0xf1ff) in (0x203c, 0x207c) or op == 0x2f3c)
    if abs_operand:
        pointed.add(long_(a + 2))
    if op == 0x487a or (op & 0xf1ff) == 0x41fa:
        disp = int.from_bytes(ram[a + 2:a + 4], "big", signed=True)
        pointed.add(a + 2 + disp)
for a in range(lo, hi - 7, 2):          # tables: two consecutive code pointers
    if is_code(long_(a)) and is_code(long_(a + 4)):
        pointed.add(long_(a))
        pointed.add(long_(a + 4))

keep, drop = [], []
for r in roots:
    name = "%06x" % r
    func = "f_" + name
    inside_other = bool(owners.get(name, set()) - {func})
    if inside_other and not callers.get(func) and r not in pointed:
        drop.append(r)
    else:
        keep.append(r)

open(out_path, "w").write("".join("%x\n" % r for r in keep))
print("entries: %d, removed: %d, kept: %d" % (len(roots), len(drop), len(keep)))
