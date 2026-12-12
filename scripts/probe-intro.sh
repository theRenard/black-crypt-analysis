#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
arek=${AREK:-ghidra/arek-env/bin/arek}
out=inputs/intro
mkdir -p "$out"
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/bcdfq BlackCrypt/data/bcdfr >/dev/null
"$arek" hunk load inputs/BlackCrypt/data/bcdfq --base 0x9e1b58 0x057000 -o "$out/hunks"
"$arek" recomp "$out/hunks_0_9e1b58.bin" --base 0x9e1b58 --auto 0x9e1b58 \
    --ret 0x9e1c38 0x9e1c5c 0x9e1c7a \
    --stub a6:-552:exec_open_library a6:-252:intuition_screen_to_front \
           a6:-30:dos_open a6:-42:dos_read a6:-300:graphics_blt_clear \
           a6:-270:graphics_wait_tof a6:-192:graphics_load_rgb4 \
           a6:-456:graphics_own_blitter a6:-462:graphics_disown_blitter \
    --extern 9e2d0e=intro_sound_start \
    --declare 'extern void exec_open_library(M68 *m);' \
              'extern void intuition_screen_to_front(M68 *m);' \
              'extern void dos_open(M68 *m);' 'extern void dos_read(M68 *m);' \
              'extern void graphics_blt_clear(M68 *m);' 'extern void graphics_wait_tof(M68 *m);' \
              'extern void graphics_load_rgb4(M68 *m);' 'extern void intro_sound_start(M68 *m);' \
              'extern void graphics_own_blitter(M68 *m);' 'extern void graphics_disown_blitter(M68 *m);' \
    --memsz 0xa00000 --oob stop --timing -o "$out/intro.c"
"${CC:-cc}" -std=c11 -O2 -I "$out" scripts/probe-intro.c -o "$out/probe"
"$out/probe" inputs/BlackCrypt/data/bcdfq inputs/BlackCrypt/data/bcdfr "$out/frame.ppm" "$out/raven.ppm"
"${CC:-cc}" -O2 -I "$out" -DINTRO_WINDOW scripts/probe-intro.c scripts/show-intro.m \
    -framework AppKit -o "$out/black-crypt"

if [ "${1:-}" = "--show" ]; then
    exec "$out/black-crypt" inputs/BlackCrypt/data/bcdfq inputs/BlackCrypt/data/bcdfr \
        "$out/frame.ppm" "$out/raven.ppm"
fi
