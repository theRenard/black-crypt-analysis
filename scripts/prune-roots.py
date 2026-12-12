#!/usr/bin/env python3
"""Toglie dai punti d'ingresso quelli che non sono funzioni vere.

Il traduttore produce una funzione C per ogni punto d'ingresso. Molti "ingressi" trovati
da `arek roots` sono invece etichette di case di uno switch dentro un'altra funzione:
tradotti a parte duplicano il codice (nel motore erano il 45% delle righe).

Un ingresso si toglie se tutte queste cose sono vere:
  1. la sua etichetta sta già dentro un'altra funzione tradotta;
  2. nessun'altra funzione lo chiama direttamente;
  3. nessuno lo usa come puntatore: né un indirizzo assoluto a 32 bit nell'immagine, né un
     `pea` / `lea d16(pc)` che lo calcoli.

uso: prune-roots.py engine.c ram.bin roots.txt NUOVO.txt LO HI
"""
import collections
import re
import sys

engine_c, ram_path, roots_path, out_path = sys.argv[1:5]
lo, hi = int(sys.argv[5], 0), int(sys.argv[6], 0)

ram = open(ram_path, "rb").read()
roots = [int(x, 16) for x in open(roots_path).read().split()]

labels = collections.defaultdict(set)      # funzione -> indirizzi delle sue istruzioni
callers = collections.defaultdict(set)     # funzione -> chiamanti diretti (altre funzioni)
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

# Indirizzi usati come puntatori. Un valore a 32 bit nel codice conta solo se è un operando
# vero (dopo jsr/jmp/pea/lea assoluti o un move.l #imm) o fa parte di una tabella di
# puntatori a codice; le parole del codice che per caso si leggono come un indirizzo no.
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
for a in range(lo, hi - 7, 2):          # tabelle: due puntatori a codice di fila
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
print("ingressi: %d, tolti: %d, restano: %d" % (len(roots), len(drop), len(keep)))
