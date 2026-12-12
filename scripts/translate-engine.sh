#!/bin/sh
# Traduce in C il motore (bcdft) così come sta in PUAE nel checkpoint del dungeon.
#
#   sh scripts/translate-engine.sh
#
# Produce inputs/engine/engine.c. Prima serve la RAM del checkpoint
# (vedi docs/engine-layout.md, "Confronto con PUAE"): lo script la crea se manca.
set -eu
cd "$(dirname "$0")/.."
arek=${AREK:-ghidra/arek-env/bin/arek}
out=inputs/engine
session=inputs/checkpoints/dungeon-mem
lo=0x57100     # base del motore in PUAE
hi=0x7fc14     # fine del codice
mkdir -p "$out"

if [ ! -f "$session/memory-000000-200000.bin" ]; then
    mkdir -p "$session"
    cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save "$session/"
    python3 scripts/reference.py session 'Black Crypt.lha' --out "$session" \
        --load-state inputs/checkpoints/dungeon.state --frames 1 \
        --memory 0:0x200000 --memory 0x980000:0x80000
fi
cp "$session/memory-000000-200000.bin" "$out/ram.bin"

# Punti di ingresso: ogni prologo LINK, più i puntatori a codice trovati da `arek roots`.
"$arek" roots "$out/ram.bin" --base 0 --lo $lo --hi $hi --json "$out/roots.json" >/dev/null
python3 -I - "$out" $lo $hi <<'PY'
import json, sys
out, lo, hi = sys.argv[1], int(sys.argv[2], 0), int(sys.argv[3], 0)
ram = open(f"{out}/ram.bin", "rb").read()
roots = {int(k, 16) for k in json.load(open(f"{out}/roots.json"))}
roots |= {a for a in range(lo, hi, 2) if ram[a:a + 2] in (b"\x4e\x56", b"\x4e\x55")}
open(f"{out}/roots.txt", "w").write("".join(f"{a:x}\n" for a in sorted(r for r in roots if lo <= r < hi and r % 2 == 0)))
PY

recomp() {
    "$arek" recomp "$out/ram.bin" --base 0 --memsz 0x200000 --slow 980000:80000 --lo $lo --hi $hi \
        --auto $lo --auto-file "$out/roots.txt" --auto-soft --oob stop --timing \
        --inline 7ba4a:words=4 7d582:words=4 \
        --jtab 7c7ce:7c86c:12:4:bra "$@"
}

# Si traduce a passaggi: ogni rifiuto di `arek recomp` elenca le frontiere (switch,
# chiamate dinamiche, librerie) che engine-flow.py risolve prima del passaggio dopo.
rm -f "$out/flow-args.txt"
printf -- '--indirect\n--dynamic\n--stub\n' > "$out/flow-args.txt"
pass=0
translate_passes() {
    while :; do
        pass=$((pass + 1))
        [ "$pass" -le 20 ] || { echo "troppi passaggi: mi fermo" >&2; exit 1; }
        indirect=$(sed -n 1p "$out/flow-args.txt")
        dynamic=$(sed -n 2p "$out/flow-args.txt")
        stubs=$(sed -n 3p "$out/flow-args.txt")
        declare=''
        for name in $(echo "$stubs" | grep -o 'lib_m[0-9]*'); do
            declare="$declare extern void $name(M68 *m);"
        done
        # Le variabili sono volutamente senza virgolette: sono liste di argomenti.
        # shellcheck disable=SC2086
        if recomp $indirect $dynamic $stubs --declare "$declare;" \
                --refusals "$out/frontiers.json" -o "$out/engine.c" >"$out/recomp.log" 2>&1; then
            break
        fi
        tail -1 "$out/recomp.log"
        [ -f "$out/frontiers.json" ] || { cat "$out/recomp.log" >&2; exit 1; }
        python3 -I scripts/engine-flow.py "$out/ram.bin" "$out/frontiers.json" "$out/flow-args.txt"
    done
}
translate_passes
# Molti ingressi trovati da `arek roots` sono etichette di case dentro un'altra funzione: tradotti
# a parte duplicano il codice. Si tolgono (vedi prune-roots.py) e si traduce di nuovo.
python3 -I scripts/prune-roots.py "$out/engine.c" "$out/ram.bin" "$out/roots.txt" "$out/roots-pruned.txt" $lo $hi
mv "$out/roots-pruned.txt" "$out/roots.txt"
translate_passes
# Il runtime del kit maschera i puntatori del blitter a 19 bit (512 KB di chip RAM, OCS):
# qui la chip RAM è da 2 MB, quindi la maschera segue MEMSZ. Senza, ogni blit con sorgente
# o destinazione sopra 512 KB legge e scrive nel posto sbagliato.
python3 -I - "$out/engine.c" <<'PY'
import sys
path = sys.argv[1]
text = open(path).read()
old = "& 0x7fffeu;   /* DMA ignores bit 0 */"
if old not in text:
    raise SystemExit("maschera dei puntatori del blitter non trovata: il kit è cambiato?")
open(path, "w").write(text.replace(old, "& (MEMSZ - 2u);   /* DMA ignores bit 0 */", 1))
PY
echo "tradotto in $pass passaggi"
wc -l "$out/engine.c"

# Compilazione e prova di collegamento (carica la RAM del checkpoint nel motore tradotto).
${CC:-cc} -std=c11 ${OPT:--O0} -c "$out/engine.c" -o "$out/engine.o"
{
    echo '#include "../../scripts/engine-stubs.h"'
    for name in $(echo "$stubs" | grep -o 'lib_m[0-9]*'); do echo "STUB(${name#lib_m})"; done
} > "$out/stubs.c"
${CC:-cc} -std=c11 ${OPT:--O0} "$out/engine.o" "$out/stubs.c" scripts/engine-smoke.c -o "$out/engine-smoke"
"$out/engine-smoke" "$out/ram.bin"

# Primo frame del dungeon: disegna la vista con il motore tradotto e la confronta con PUAE.
${CC:-cc} -std=c11 ${OPT:--O0} -I"$out" scripts/engine-frame.c "$out/stubs.c" -o "$out/engine-frame"
(cd "$out" && ./engine-frame ram.bin "../checkpoints/dungeon-mem/memory-980000-80000.bin" 1) || true
python3 scripts/frame-image.py "$out" "$session" "$out/frame-compare.png"
