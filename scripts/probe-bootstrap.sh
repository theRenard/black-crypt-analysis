#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
input=${1:-inputs/BlackCrypt/data/bcdft}
if [ "$#" -eq 0 ] && [ -f 'Black Crypt.lha' ]; then
    7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/bcdft >/dev/null
fi
arek=${AREK:-ghidra/arek-env/bin/arek}
out=inputs/bootstrap
mkdir -p "$out"
"$arek" hunk load "$input" --base 0x020000 0x021000 0x04a000 0x055000 0x056000 0x057000 0x06d000 -o "$out/hunks"
python3 - "$out" <<'PY'
from pathlib import Path
import struct
import sys

out = Path(sys.argv[1])
memory = bytearray(0x080000)
bases = (0x020000, 0x021000, 0x04A000, 0x055000, 0x056000, 0x057000, 0x06D000)
hunks = [out / f"hunks_{index}_{base:06x}.bin" for index, base in enumerate(bases)]
sizes = (80, 166676, 40808, 4, 496, 84976, 18684)
for index, hunk in enumerate(hunks):
    base = bases[index]
    data = hunk.read_bytes()
    if len(data) != sizes[index]:
        raise SystemExit(f"Unexpected size for bcdft hunk {index}: {len(data)}")
    next_link = (bases[index + 1] - 4) // 4 if index < 6 else 0
    struct.pack_into(">II", memory, base - 8, len(data) + 8, next_link)
    memory[base:base + len(data)] = data
struct.pack_into(">I", memory, 4, 0x10000)  # Synthetic Exec base.
(out / "before.bin").write_bytes(memory)
# 68000 fixture. Supply the same initial registers and stack as the C host.
fixture = bytes.fromhex(
    "33fc7fff00dff09a"    # MOVE.W #$7fff,$dff09a
    "21fc000100000004"    # MOVE.L #$10000,$4.w
    "4cf97fff00010040"    # MOVEM.L $10040,D0-D7/A0-A6 (zero-filled table)
    "4ff90001f000"        # LEA $1f000,A7
    "4ef900020000"        # JMP $20000
)
memory[0x10000:0x10000 + len(fixture)] = fixture
memory[0x0FF2E:0x0FF30] = bytes.fromhex("4e75")  # Exec FreeMem veneer.
(out / "adf-payload.bin").write_bytes(memory[0x0F000:0x71900])
PY
translate() {
    image=$1
    shift
    "$arek" recomp "$image" --base 0 --memsz 0x080000 --oob stop \
        --indirect 02000c=02003c 02000e=056000 \
        056004=02003c 056010=02003c 05601e=02003c 05603e=02003c \
        --timing "$@"
}
translate "$out/before.bin" --auto 0x020000 \
    --declare 'extern void exec_free_mem(M68 *m);' --stub a6:-210:exec_free_mem \
    -o "$out/bootstrap.c"
${CC:-cc} -arch arm64 -std=c11 -O2 -I "$out" scripts/probe-bootstrap.c -o "$out/probe"
"$out/probe" "$out/before.bin" "$out/after.bin"

translate "$out/after.bin" --auto 0x020000 0x021000 0x0491a0 \
    --declare 'extern void exec_free_mem(M68 *m);' 'extern void exec_supervisor(M68 *m);' \
              'extern void exec_old_open_library(M68 *m);' \
              'extern void exec_alert(M68 *m);' 'extern void exec_alloc_mem(M68 *m);' \
              'extern void exec_find_task(M68 *m);' \
    --stub a6:-210:exec_free_mem a6:-30:exec_supervisor a6:-408:exec_old_open_library a6:-108:exec_alert \
           a6:-198:exec_alloc_mem a6:-294:exec_find_task \
    --ret 0x04924e -o "$out/startup.c"
${CC:-cc} -arch arm64 -std=c11 -O2 -I "$out" -DSTARTUP scripts/probe-bootstrap.c -o "$out/probe-startup"
"$out/probe-startup" "$out/before.bin"

"$arek" adf build "$out/bootstrap.adf" --payload "$out/adf-payload.bin" \
    --load 0xf000 --entry 0x10000 --stack 0x1f000
