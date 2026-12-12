#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
state=
if [ "${1:-}" = "--checkpoint" ]; then
    if [ "$#" -lt 3 ] || [ "$#" -gt 4 ]; then
        printf 'Usage: %s --checkpoint state-file checkpoint-directory [game.lha]\n' "$0" >&2
        exit 2
    fi
    state=$2
    checkpoint_dir=$3
    shift 3
fi
archive=${1:-"$root/Black Crypt.lha"}
case "$archive" in /*) ;; *) archive="$PWD/$archive" ;; esac
app=${RETROARCH_APP:-/Applications/RetroArch.app}
core=${PUAE_CORE:-"$HOME/Library/Application Support/RetroArch/cores/puae_libretro.dylib"}
whd=${WHDLOAD_DIR:-"$HOME/Documents/RetroArch/saves/PUAE/WHDLoad"}
play="$root/inputs/play"

for file in "$archive" "$app/Contents/MacOS/RetroArch" "$core" \
    "$whd/Devs/Kickstarts/kick40068.A1200" "$whd/Devs/Kickstarts/kick34005.A500"; do
    if [ ! -r "$file" ]; then
        printf 'Missing local input: %s\n' "$file" >&2
        exit 1
    fi
done

autoload=false
if [ -n "$state" ]; then
    if [ ! -r "$state" ] || [ ! -d "$checkpoint_dir/save/WHDSaves" ]; then
        printf 'Provide the PUAE state and its checkpoint directory with save/WHDSaves.\n' >&2
        exit 1
    fi
    python3 - "$state" "$archive" "$core" <<'PY'
from pathlib import Path
import hashlib
import json
import sys

state, archive, core = (Path(arg) for arg in sys.argv[1:])
manifest = state.with_suffix(state.suffix + ".json")
if manifest.is_file():
    expected = json.loads(manifest.read_text())
    for name, path in (("content_sha256", archive), ("core_sha256", core)):
        with path.open("rb") as source:
            if hashlib.file_digest(source, "sha256").hexdigest() != expected[name]:
                raise SystemExit(f"Checkpoint does not match {path}")
PY
    mkdir -p "$root/inputs/checkpoints"
    play=$(mktemp -d "$root/inputs/checkpoints/retroarch.XXXXXXXX")
    autoload=true
fi

mkdir -p "$play/system" "$play/save/PUAE"
if [ -n "$state" ]; then
    name=${archive##*/}
    cp "$state" "$play/save/PUAE/${name%.*}.state.auto"
    cp -R "$checkpoint_dir/save/WHDSaves" "$play/save/PUAE/"
fi
if [ ! -d "$play/save/PUAE/WHDLoad" ]; then
    cp -R "$whd" "$play/save/PUAE/WHDLoad"
fi
cp "$whd/Devs/Kickstarts/kick40068.A1200" "$play/system/kick40068.A1200"
cp "$whd/Devs/Kickstarts/kick34005.A500" "$play/system/kick34005.A500"
cp "$play/system/kick40068.A1200" "$play/system/kick31.rom"
cp "$play/system/kick34005.A500" "$play/system/kick13.rom"

cat > "$play/retroarch.cfg" <<CONFIG
system_directory = "$play/system"
savefile_directory = "$play/save"
savestate_directory = "$play/save"
screenshot_directory = "$play"
core_options_path = "$play/cores.opt"
config_save_on_exit = "false"
savestate_auto_load = "$autoload"
video_fullscreen = "false"
CONFIG
cat > "$play/cores.opt" <<OPTIONS
puae_use_whdload = "files"
puae_use_whdload_buttonwait = "disabled"
OPTIONS

log=$(mktemp "$play/play.XXXXXXXX")
printf 'RetroArch log: %s\n' "$log"
open -na "$app" --args --verbose --log-file "$log" \
    --config "$play/retroarch.cfg" -L "$core" "$archive"
