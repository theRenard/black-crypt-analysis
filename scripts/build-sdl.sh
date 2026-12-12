#!/bin/sh
# Builds the SDL2 frontend on top of the translated engine and runs it.
#
#   sh scripts/build-sdl.sh                 opens the window (arrows: turn, R: redraw, Esc: quit)
#   sh scripts/build-sdl.sh --screenshot out.bmp --turn 1
#
# Builds without optimisation (-O0: 8 seconds, the game still runs at 50 frames per second); OPT=-O1 to optimise (about 8 minutes).
# Requires `sh scripts/translate-engine.sh` to have run first (it creates inputs/engine/engine.c and stubs.c).
# Requires SDL2 (macOS: brew install sdl2; Linux: libsdl2-dev; Windows: MSYS2 mingw-w64-sdl2).
set -eu
cd "$(dirname "$0")/.."
out=inputs/engine
session=inputs/checkpoints/dungeon-mem
if [ ! -f "$out/stubs.c" ]; then
    echo "missing $out/stubs.c: run sh scripts/translate-engine.sh first" >&2
    exit 1
fi
# shellcheck disable=SC2046
${CC:-cc} -std=c11 ${OPT:--O0} -I"$out" $(sdl2-config --cflags) scripts/engine-sdl.c "$out/stubs.c" \
    $(sdl2-config --libs) -o "$out/engine-sdl"
exec "$out/engine-sdl" "$out/ram.bin" "$session/memory-980000-80000.bin" "$@"
