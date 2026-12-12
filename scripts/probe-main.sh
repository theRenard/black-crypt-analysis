#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
arek=${AREK:-ghidra/arek-env/bin/arek}
out=inputs/main
data=inputs/BlackCrypt/data
mkdir -p "$out"
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/BlackCrypt BlackCrypt/data/configuration.dat \
    BlackCrypt/data/bcdfq BlackCrypt/data/bcdfr BlackCrypt/data/bcdfp BlackCrypt/data/bcdfo >/dev/null
"$arek" hunk load "$data/BlackCrypt" --base 0x9ddec0 0x9e0f98 0x9e1108 -o "$out/hunks"
"$arek" hunk load "$data/bcdfq" --base 0x9e1b58 0x057000 -o "$out/intro"
"$arek" hunk load "$data/bcdfp" --base 0x650000 0x656000 0x657000 -o "$out/party"
python3 - "$out" <<'PY'
from pathlib import Path
import sys

out = Path(sys.argv[1])
memory = bytearray(0xa00000)
for address, name in ((0x9ddec0, "hunks_0_9ddec0.bin"), (0x9e1b58, "intro_0_9e1b58.bin"),
                      (0x650000, "party_0_650000.bin")):
    segment = (out / name).read_bytes()
    memory[address:address + len(segment)] = segment
(out / "translate.bin").write_bytes(memory)
PY
"$arek" recomp "$out/translate.bin" --base 0 --memsz 0xa00000 \
    --resume --auto 0x9ddec0 0x9e1b58 0x650000 --ret 0x9e08ac 0x9e0960 0x9de6d8 0x9de0f4 0x65430a 0x65436a 0x6543be 0x6543f0 0x6512d2 \
    --extern 9de406=game_error 6541ae=game_error 655428=game_exit 6521ca=game_error 9e0da8=game_exit 9e2d0e=intro_sound_start 9e1e6c=intro_sound_end 9e2d36=intro_sound_end \
    --indirect 9de9ec=9e1b58 9dee6c=9dee2a 9de5b2=9de580 9de0ec=9ddfb6 --hook 9e1b58=intro_entered 9ddf4c=intro_returned 9ded0a=menu_ready \
    --stub a6:-30:exec_supervisor a6:-408:exec_old_open_library a6:-108:exec_alert \
           a6:-198:exec_alloc_mem a6:-294:exec_find_task a6:-54:dos_input a6:-60:dos_output \
           a6:-84:dos_lock a6:-90:dos_unlock a6:-96:dos_dup_lock a6:-126:dos_current_dir a6:-42:dos_read a6:-36:dos_close \
           a6:-330:exec_alloc_signal a6:-336:exec_free_signal a6:-354:exec_add_port \
           a6:-552:exec_open_library a6:-390:graphics_init_bitmap a6:-204:intuition_open_window \
           a6:-288:graphics_set_rgb4 a6:-252:intuition_screen_to_front a6:-78:intuition_close_workbench \
           a6:-150:dos_load_seg a6:-156:dos_unload_seg a6:-300:graphics_blt_clear \
           a6:-318:exec_wait a6:-372:exec_get_msg a6:-378:exec_reply_msg \
           a6:-138:dos_create_proc a6:-366:exec_put_msg a6:-384:exec_wait_port \
           a6:-270:graphics_wait_tof a6:-192:graphics_load_rgb4 a6:-456:graphics_own_blitter a6:-462:graphics_disown_blitter \
    --declare 'extern void dos_input(M68 *m);' 'extern void dos_output(M68 *m);' \
              'extern void exec_supervisor(M68 *m);' 'extern void exec_old_open_library(M68 *m);' \
              'extern void exec_alert(M68 *m);' 'extern void exec_alloc_mem(M68 *m);' \
              'extern void exec_find_task(M68 *m);' 'extern void game_error(M68 *m);' \
              'extern void dos_lock(M68 *m);' 'extern void dos_unlock(M68 *m);' 'extern void dos_dup_lock(M68 *m);' 'extern void dos_current_dir(M68 *m);' \
              'extern void dos_read(M68 *m);' 'extern void dos_close(M68 *m);' \
              'extern void exec_alloc_signal(M68 *m);' 'extern void exec_free_signal(M68 *m);' \
              'extern void exec_add_port(M68 *m);' 'extern void exec_open_library(M68 *m);' \
              'extern void graphics_init_bitmap(M68 *m);' 'extern void intuition_open_window(M68 *m);' \
              'extern void graphics_set_rgb4(M68 *m);' 'extern void intuition_screen_to_front(M68 *m);' \
              'extern void intuition_close_workbench(M68 *m);' 'extern void dos_load_seg(M68 *m);' \
              'extern void dos_unload_seg(M68 *m);' 'extern void game_exit(M68 *m);' \
              'extern void dos_create_proc(M68 *m);' 'extern void exec_put_msg(M68 *m);' \
              'extern void exec_wait_port(M68 *m);' 'extern void exec_wait(M68 *m);' 'extern void exec_get_msg(M68 *m);' 'extern void exec_reply_msg(M68 *m);' \
              'extern void graphics_blt_clear(M68 *m);' 'extern void graphics_wait_tof(M68 *m);' \
              'extern void graphics_load_rgb4(M68 *m);' 'extern void graphics_own_blitter(M68 *m);' \
              'extern void graphics_disown_blitter(M68 *m);' 'extern void intro_sound_start(M68 *m);' \
    --refusals "$out/frontiers.json" --oob stop --timing -o "$out/main.c"
"${CC:-cc}" -std=c11 -O2 -I "$out" scripts/probe-main.c -o "$out/probe"
"$out/probe" "$out/hunks_0_9ddec0.bin" "$out/hunks_1_9e0f98.bin" "$data/configuration.dat" \
    "$data/bcdfq" "$data/bcdfr" "$out/title.ppm" "$out/menu.ppm" \
    "$out/party_0_650000.bin" "$out/party_1_656000.bin" "$data/bcdfo" "$out/bcdfp-bcdfo.bin"
