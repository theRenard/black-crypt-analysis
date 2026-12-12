# PUAE checkpoints and guest memory

## Resume character creation

The input replay reaches the original Character Generation screen at
2,900 frames. Capture it in a fresh directory using the reference
`system/` and `save/` directories from the dungeon replay.

```sh
party=$(mktemp -d inputs/checkpoints/party-state.XXXXXXXX)
cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save "$party/"
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out "$party" --frames 2900 --inputs scripts/scenarios/enter-dungeon.json \
    --save-state "$party/party.state" --memory 0:0x100000 --memory 0x980000:0x80000
sh scripts/play-macos.sh --checkpoint "$party/party.state" "$party"
```

The capture includes the original frame, CPU registers and the two
memory ranges. A fresh headless PUAE run restored the Character
Generation screen and RetroArch logged a successful restore on macOS.

To compare independent restores, run the following twice. Each run
uses its own copy of the checkpoint's save directory.

```sh
restored=$(mktemp -d inputs/checkpoints/party-restored.XXXXXXXX)
cp -R "$party/system" "$party/save" "$restored/"
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out "$restored" --load-state "$party/party.state" --frames 12 \
    --memory 0:0x100000 --memory 0x980000:0x80000
```

In the recorded test, the two restored runs matched on all 206,640 RGB
pixels, the CPU registers and both memory dumps. The restored frame and
the frame captured before saving differed by 270 pixels. Compare runs
at the same frame offset after restore.

## Resume the recorded dungeon

The local checkpoint is `inputs/checkpoints/dungeon.state`. It includes
PUAE's serialized machine state. Keep the companion `.state.json` and the
checkpoint directory with it. The game also writes ordinary Amiga files,
which the launcher copies to a separate RetroArch session directory.

```sh
sh scripts/play-macos.sh --checkpoint inputs/checkpoints/dungeon.state \
    inputs/checkpoints/original
```

This loads the checkpoint into RetroArch using the local core, ROMs and
game archive. It opens an isolated session with its own save files and
log. The launcher checks the core and archive SHA-256 values recorded at
capture time. The raw machine state is tied to the PUAE build used here.

## Capture and inspect

The example uses the core and reference directories from the README.
Start with a fresh `inputs/checkpoints/original/` containing the
reference `system/` contents and a `save/` directory with WHDLoad
support files. Run the input replay for the local archive.

```sh
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out inputs/checkpoints/original --frames 8501 \
    --inputs scripts/scenarios/enter-dungeon.json \
    --save-state inputs/checkpoints/dungeon.state \
    --memory 0:0x100000 --memory 0x980000:0x80000
```

The dump `memory-000000-100000.bin` covers the first 1 MiB of guest
memory. `memory-980000-80000.bin` covers the range containing the
parent program, libraries and process state in this reference run.
`session-registers.json` holds the program counter and D0–D7/A0–A7,
and `session.png` is the frame. Use a raw loader in Ghidra with
the start address in the memory filename as its base. For a quick
look at the parent entry inside the high dump:

```sh
xxd -s 0x5dec0 -l 64 inputs/checkpoints/original/memory-980000-80000.bin
```

Use a fresh output directory with copies of both the checkpoint's
`system/` and `save/` before reloading with the headless driver.

```sh
mkdir -p inputs/checkpoints/resumed
cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save \
    inputs/checkpoints/resumed/
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out inputs/checkpoints/resumed --load-state inputs/checkpoints/dungeon.state \
    --frames 12 --memory 0:0x100000 --memory 0x980000:0x80000
```

Input rows are `[first_frame, end_frame, device, key, value]`. The
end frame is exclusive. Frame numbers are relative to the run, starting
from zero on a restored session. Mouse device is 2. Keys 0, 1 and 2
are horizontal delta, vertical delta and the left button.

The dungeon image matched byte for byte after restoring and running
12 frames without input. A second check restored the same state in two
fresh processes, applied one identical mouse movement, and ran 30
frames. The two resulting screenshots, CPU register snapshots and both
memory dumps matched byte for byte. The picture after movement differed
from the original checkpoint image. This verifies replay repeatability
for the tested path. Full CPU/RAM parity at each checkpoint between PUAE
and native code remains a separate acceptance check.

The native startup and party handshake probe can be run with
`sh scripts/probe-main.sh`. See the [startup trace and hunk mapping](amiga-research.md)
for the current native path and where the original and the probe use
different guest addresses.
