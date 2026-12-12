"""Survey of the unpacked bcdft engine: C code vs the assembly hardware layer.

Usage: python3 scripts/engine-survey.py [inputs/bootstrap/relocated.bin]
Needs the Amiga RE Kit package (ghidra/arek-env). Counts are from static
flow analysis from the entry and the level 3 interrupt handler.
"""
import collections, glob, re, sys
sys.path.insert(0, glob.glob('ghidra/arek-env/lib/*/site-packages')[0])
from arek.m68k import decoder

BASE, ASM_LO = 0x21000, 0x3b800
VBL = 0x3f928                      # installed at $6c by 0x3eed0
data = open(sys.argv[1] if len(sys.argv) > 1 else 'inputs/bootstrap/relocated.bin', 'rb').read()
tree = decoder.call_tree(data, BASE, [BASE, VBL], BASE, BASE + len(data))
# the VBL handler pushes its frame tasks with PEA and chains them with RTS
tasks = [0x4056a, 0x40482, 0x40008, 0x3fcc2, 0x3fd78, 0x3fe12, 0x3fb88,
         0x3fef0, 0x401d4, 0x4043c, 0x3f976]
for k, v in decoder.call_tree(data, BASE, tasks, BASE, BASE + len(data)).items():
    tree.setdefault(k, v)

def hw(entry):
    c = collections.Counter()
    for i in tree[entry][0].values():
        if '$bfe' in i.text or '$bfd' in i.text:
            c['cia'] += 1
        if i.text.startswith('jsr') or entry < ASM_LO:
            continue
        for m in re.finditer(r'\((\d+),a6\)', i.text):
            o = int(m.group(1))
            c['blitter' if 0x40 <= o <= 0x74 else 'audio' if 0xa0 <= o <= 0xdf else
              'copper' if 0x80 <= o <= 0x8a else
              'dma/irq' if o in (0x02, 0x1c, 0x1e, 0x96, 0x9a, 0x9c, 0x9e) else 'other'] += 1
    return c

is_c = lambda e: e < ASM_LO
link = lambda e: e in tree[e][0] and tree[e][0][e].text.startswith('link')
c_fn = [e for e in tree if is_c(e)]
asm = [e for e in tree if not is_c(e)]
n = lambda es: sum(len(tree[e][0]) for e in es)
links = sum(1 for i in range(0, ASM_LO - BASE, 2) if data[i:i + 2] in (b'NU', b'NV'))
api = {x for e in c_fn for x in tree[e][1] if not is_c(x)}
direct = [e for e in asm if hw(e)]
total = sum((hw(e) for e in asm), collections.Counter())

print(f'image {len(data)} bytes, C region ${BASE:x}-${ASM_LO:x}, asm region ${ASM_LO:x}-${BASE+len(data):x}')
print(f'C functions: {links} LINK prologues, {len(c_fn)} reached statically ({n(c_fn)} insns)')
print(f'asm routines reached: {len(asm)} ({n(asm)} insns)')
print(f'asm entry points called from C: {len(api)}')
print(f'asm routines touching hardware directly: {len(direct)} ({n(direct)} insns)')
print('hardware accesses by kind:', dict(total))
