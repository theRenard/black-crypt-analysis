#!/bin/sh
# Compila il frontend SDL2 sul motore tradotto e lo avvia.
#
#   sh scripts/build-sdl.sh                 apre la finestra (frecce: girano, R ridisegna, Esc esce)
#   sh scripts/build-sdl.sh --screenshot out.bmp --turn 1
#
# Compila senza ottimizzazioni (-O0: 8 secondi, il gioco gira comunque a 50 quadri al secondo); OPT=-O1 per ottimizzare (circa 8 minuti).
# Prima serve `sh scripts/translate-engine.sh` (crea inputs/engine/engine.c e stubs.c).
# Richiede SDL2 (macOS: brew install sdl2; Linux: libsdl2-dev; Windows: MSYS2 mingw-w64-sdl2).
set -eu
cd "$(dirname "$0")/.."
out=inputs/engine
session=inputs/checkpoints/dungeon-mem
if [ ! -f "$out/stubs.c" ]; then
    echo "manca $out/stubs.c: lancia prima sh scripts/translate-engine.sh" >&2
    exit 1
fi
# shellcheck disable=SC2046
${CC:-cc} -std=c11 ${OPT:--O0} -I"$out" $(sdl2-config --cflags) scripts/engine-sdl.c "$out/stubs.c" \
    $(sdl2-config --libs) -o "$out/engine-sdl"
exec "$out/engine-sdl" "$out/ram.bin" "$session/memory-980000-80000.bin" "$@"
