#!/bin/sh
# Translate the engine (bcdft) to C, as it sits in PUAE in the dungeon checkpoint.
#
#   sh scripts/translate-engine.sh
#
# Produces inputs/engine/engine.c. It first needs the checkpoint RAM
# (see docs/engine-layout.md, "Comparison with PUAE"): the script creates it if missing.
set -eu
cd "$(dirname "$0")/.."
arek=${AREK:-ghidra/arek-env/bin/arek}
out=inputs/engine
session=inputs/checkpoints/dungeon-mem
lo=0x57100     # engine base in PUAE
hi=0x7fc14     # end of the code
mkdir -p "$out"

if [ ! -f "$session/memory-000000-200000.bin" ]; then
    mkdir -p "$session"
    cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save "$session/"
    python3 scripts/reference.py session 'Black Crypt.lha' --out "$session" \
        --load-state inputs/checkpoints/dungeon.state --frames 1 \
        --memory 0:0x200000 --memory 0x980000:0x80000
fi
cp "$session/memory-000000-200000.bin" "$out/ram.bin"

# Entry points: every LINK prologue, plus the code pointers found by `arek roots`.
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

# Translation proceeds in passes: each refusal from `arek recomp` lists the frontiers (switches,
# dynamic calls, libraries) that engine-flow.py resolves before the next pass.
rm -f "$out/flow-args.txt"
printf -- '--indirect\n--dynamic\n--stub\n' > "$out/flow-args.txt"
pass=0
translate_passes() {
    while :; do
        pass=$((pass + 1))
        [ "$pass" -le 20 ] || { echo "too many passes: stopping" >&2; exit 1; }
        indirect=$(sed -n 1p "$out/flow-args.txt")
        dynamic=$(sed -n 2p "$out/flow-args.txt")
        stubs=$(sed -n 3p "$out/flow-args.txt")
        declare=''
        for name in $(echo "$stubs" | grep -o 'lib_m[0-9]*'); do
            declare="$declare extern void $name(M68 *m);"
        done
        # The variables are deliberately unquoted: they are argument lists.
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
# Many entries found by `arek roots` are case labels inside another function: translated
# separately they duplicate the code. They are removed (see prune-roots.py) and translation is run again.
python3 -I scripts/prune-roots.py "$out/engine.c" "$out/ram.bin" "$out/roots.txt" "$out/roots-pruned.txt" $lo $hi
mv "$out/roots-pruned.txt" "$out/roots.txt"
translate_passes
# The kit's runtime masks blitter pointers to 19 bits (512 KB of chip RAM, OCS):
# here chip RAM is 2 MB, so the mask follows MEMSZ. Without this, every blit whose source
# or destination is above 512 KB reads and writes the wrong place.
python3 -I - "$out/engine.c" <<'PY'
import sys
path = sys.argv[1]
text = open(path).read()
old = "& 0x7fffeu;   /* DMA ignores bit 0 */"
if old not in text:
    raise SystemExit("blitter pointer mask not found: has the kit changed?")
open(path, "w").write(text.replace(old, "& (MEMSZ - 2u);   /* DMA ignores bit 0 */", 1))
PY
echo "translated in $pass passes"
wc -l "$out/engine.c"

# Compile and link test (loads the checkpoint RAM into the translated engine).
${CC:-cc} -std=c11 ${OPT:--O0} -c "$out/engine.c" -o "$out/engine.o"
{
    echo '#include "../../scripts/engine-stubs.h"'
    for name in $(echo "$stubs" | grep -o 'lib_m[0-9]*'); do echo "STUB(${name#lib_m})"; done
} > "$out/stubs.c"
${CC:-cc} -std=c11 ${OPT:--O0} "$out/engine.o" "$out/stubs.c" scripts/engine-smoke.c -o "$out/engine-smoke"
"$out/engine-smoke" "$out/ram.bin"

# First dungeon frame: draws the view with the translated engine and compares it with PUAE.
${CC:-cc} -std=c11 ${OPT:--O0} -I"$out" scripts/engine-frame.c "$out/stubs.c" -o "$out/engine-frame"
(cd "$out" && ./engine-frame ram.bin "../checkpoints/dungeon-mem/memory-980000-80000.bin" 1) || true
python3 scripts/frame-image.py "$out" "$session" "$out/frame-compare.png"
