# PUAE checkpoints and guest memory

> Technical terms are explained in the [glossary](glossary.md).

## Resuming character creation

The input replay reaches the original Character Generation screen at
2,900 frames. Capture it in a new directory using the `system/` and `save/`
reference directories of the dungeon replay.

```sh
party=$(mktemp -d inputs/checkpoints/party-state.XXXXXXXX)
cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save "$party/"
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out "$party" --frames 2900 --inputs scripts/scenarios/enter-dungeon.json \
    --save-state "$party/party.state" --memory 0:0x100000 --memory 0x980000:0x80000
sh scripts/play-macos.sh --checkpoint "$party/party.state" "$party"
```

The capture includes the original frame, the CPU registers and the two
memory ranges. A new headless PUAE run restored the Character Generation
screen, and RetroArch recorded a successful restore on macOS.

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
pixel values, on the CPU registers and on both memory dumps. The restored frame and
the frame captured before saving differed by 270 pixels. Compare runs
at the same frame offset after the restore.

## Resuming the recorded dungeon

The local checkpoint is `inputs/checkpoints/dungeon.state`. It contains
the serialized PUAE machine state. Keep the associated `.state.json`
and the checkpoint directory together with it. The game also writes ordinary Amiga files,
which the launcher copies into a separate RetroArch session directory.

```sh
sh scripts/play-macos.sh --checkpoint inputs/checkpoints/dungeon.state \
    inputs/checkpoints/original
```

This loads the checkpoint in RetroArch using the local core, ROMs and
game archive. It opens an isolated session with its own save files and
logs. The launcher verifies the SHA-256 values of the core and archive recorded at
capture time. The raw machine state is tied to the PUAE build used here.

## Capture and inspection

The example uses the core and the reference directories given in the README.
Start from a fresh `inputs/checkpoints/original/` that contains the
reference contents of `system/` and a `save/` directory with the WHDLoad
support files. Replay the inputs for the local archive.

```sh
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out inputs/checkpoints/original --frames 8501 \
    --inputs scripts/scenarios/enter-dungeon.json \
    --save-state inputs/checkpoints/dungeon.state \
    --memory 0:0x100000 --memory 0x980000:0x80000
```

The `memory-000000-100000.bin` dump covers the first MiB of guest
memory. `memory-980000-80000.bin` covers the range that contains the
parent program, the libraries and the process state in this reference run.
`session-registers.json` contains the program counter and D0–D7/A0–A7,
and `session.png` is the frame. In Ghidra use a raw loader with
the starting address present in the memory file name as the base. For a
quick look at the parent's entry in the high dump:

```sh
xxd -s 0x5dec0 -l 64 inputs/checkpoints/original/memory-980000-80000.bin
```

Use a new output directory with copies of both the checkpoint's `system/` and
`save/` before reloading with the headless driver.

```sh
mkdir -p inputs/checkpoints/resumed
cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save \
    inputs/checkpoints/resumed/
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out inputs/checkpoints/resumed --load-state inputs/checkpoints/dungeon.state \
    --frames 12 --memory 0:0x100000 --memory 0x980000:0x80000
```

The input rows are `[first_frame, end_frame, device, key, value]`. The
end frame is excluded. Frame numbers are relative to the run and start
from zero in a restored session. The mouse is device 2. Keys 0, 1 and 2
are the horizontal delta, the vertical delta and the left button.

The dungeon image matched byte for byte after restoring and running
12 frames with no input. A second check restored the same state in two
new processes, applied an identical mouse movement and ran 30
frames. The two resulting screenshots, the CPU register snapshots and both
memory dumps matched byte for byte. The image after the movement differed
from that of the original checkpoint. This verifies the repeatability of the replay
for the tested path. Full CPU/RAM parity at every checkpoint between PUAE
and native code remains a separate acceptance check.

The native startup and party handshake probe runs with
`sh scripts/probe-main.sh`. See the [startup trace and hunk mapping](amiga-research.md)
for the current native path and for the points where the original and the probe use
different guest addresses.
