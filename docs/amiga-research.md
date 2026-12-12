# Amiga reverse engineering and the Black Crypt title path

## What the Amiga projects teach

- **Turrican II.** The Amiga RE Kit playbook describes tracing the boot chain,
  comparing each unpacked stage with emulator RAM, then translating resident
  code and overlays. A comparison that starts from a captured state can miss
  startup defects because the capture already contains the initialized state.
  Black Crypt should also be checked from a cold start.
  [Amiga RE Kit rebuild playbook](https://github.com/smikes75/amiga-re-kit/blob/main/docs/REBUILD-PLAYBOOK.md)
- **Superfrog.** The Kit credits this work for the Hunk reader and
  byte-level comparison tools. For Black Crypt, use the actual segment bases
  read from the emulated segment list, relocate the local hunks to those
  addresses, and compare code and data before treating them as translation
  inputs. The two hunks may be far apart in guest memory.
  [Amiga RE Kit module provenance](https://github.com/smikes75/amiga-re-kit#modules)
- **Ambermoon.** The original-code analysis documents a Ghidra and FS-UAE
  workflow for mapping live addresses back to the loaded module.
  Ambermoon.net is a C# reimplementation that provides useful examples of
  documenting data formats and game behavior. The method applicable here is
  correlating a known point in the original runtime with local disassembly.
  [Reverse-engineering guide](https://github.com/kermitfrog/Amiga-Re-Engineering)
  · [Original game research](https://github.com/Pyrdacor/Ambermoon)
  · [C# implementation](https://github.com/Pyrdacor/Ambermoon.net)

## What is inside this archive

`Black Crypt.lha` is an LHA archive containing a file-based WHDLoad
installation. Extract the members before classifying them. The Workbench
icon names WHDLoad as the tool and specifies `SLAVE=BlackCrypt.Slave`.
The slave is a WHDLoad loader and patch module. The game directory contains
five files with valid Amiga Hunk executable headers verified by Amiga RE Kit:
`BlackCrypt`, `bcdfp`, `bcdfq`, `bcdft` and `bcdfu`. The file names alone
give no startup order. The public WHDLoad page documents this install
and its Kickstart 1.3 dependency.
[Black Crypt WHDLoad install](https://www.whdload.de/games/BlackCrypt.html)
· [WHDLoad programming documentation](https://www.whdload.de/docs/en/howto.html)

The local archive has SHA-256
`b858537c2515e6f793136f72d7024e0c4d2fe9062a9e359a3e0d7af1d7f6c82e`.

## Verified execution through the title

A full PUAE run of the WHDLoad archive recorded this sequence. The frame
numbers can vary between runs. Addresses are guest runtime addresses.

| Event | Location | Observation |
| --- | --- | --- |
| WHDLoad installs the game under Kickstart 1.3 | `0x9fe29e` | `LoadSeg("BlackCrypt")` |
| Main executable starts | `0x9ddec0` | Entry of `BlackCrypt/data/BlackCrypt` |
| Main executable loads the intro | `0x9de9c4` | `LoadSeg("bcdfq")`, at first code hunk + `0xb04` |
| Main executable calls the intro | `0x9de9ec` | `JSR (A1)` at hunk + `0xb2c`, target `0x9e1b58`, argument `A0 = 0x9e0ff4` |
| Intro opens a data file | `0x9e1ee6` | `Open("bcdfr")` from the `bcdfq` code hunk |
| PUAE emits the reference frames | Frames 400 and 1450 | Raven credits and Black Crypt title |

The title run observed no call loading `bcdft` through frame 1450.
That establishes the path for this archive and no-input scenario.
The earlier experiment on `bcdft` remains a verified bootstrap test
in a synthetic environment. In addition, the local WHDLoad slave
has a patch routine at its code offset `0x1338` that replaces a matching
`bcdft` bootstrap handoff with a jump to slave code. The isolated ADF
test has no such patch.

The native title probe now executes the `bcdfq` intro through its
palette changes and 96 blits. The 320×200 result matches PUAE pixel for
pixel. It uses host-initialized display state at the intro entry.

The full archive trace records entry state and each distinct A6-relative
library call site in the parent before it calls `bcdfq`. In the recorded
run, startup begins with Exec `OldOpenLibrary("dos.library")` at
`0x9e07aa`, `AllocMem` at `0x9e0802`, and `FindTask` at `0x9e086c`.
Later calls set up files, graphics and Intuition. `LoadSeg("bcdfq")`
remains at `0x9de9c4`. The loader below reproduced the parent's
12,496 code bytes and 360 data bytes at entry.

```sh
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/BlackCrypt
ghidra/arek-env/bin/arek hunk load inputs/BlackCrypt/data/BlackCrypt \
    --base 0x9ddec0 0x9e0f98 0x9e1108 -o inputs/reference/live-parent
cmp inputs/reference/blackcrypt-code.bin inputs/reference/live-parent_0_9ddec0.bin
cmp inputs/reference/blackcrypt-data.bin inputs/reference/live-parent_1_9e0f98.bin
```

## From the title to a playable dungeon

A second PUAE run exercised **Create New Party**, **Enter Crypt**, and
**Save As Game A**. After clicking the prompt to begin, it reached the
dungeon with the party, inventory and movement controls visible. A new
emulator session loaded the same slot and returned to the dungeon. The
test used its own save directory. This extended trace observed
`LoadSeg("bcdft")` at `0x9de8b0`, after saving the party and before the
dungeon appeared. Its offset in the parent code hunk is `0x09f0`.
It is part of the full game's startup into gameplay.

For the native macOS build, the milestones are:

1. Run the translated parent from its own entry to the already verified
   title path. Compare the library calls and intro arguments with PUAE.
2. Run the menu and party creation, then start the translated `bcdft`
   process with the Exec message exchange measured during dungeon entry.
3. Compare an in-dungeon sequence with movement, inventory, combat,
   audio and a save/load round trip against the original. Extend the
   comparisons across the campaign and ending before calling the
   full native game complete.

## Party creation starts in a separate process

The recorded menu click selects **Create New Party**. In the full original
run, the main executable calls `LoadSeg("bcdfp")` at `0x9de8b0` and creates
process **BC Game** with a 4 KiB stack at `0x9de8dc`. PUAE captured the
child's entries at `0x9e1b88` (code), `0x9e71a0` (data), `0x9e12a8`
(BSS). All 25,756 code and data bytes matched the local file relocated to
those bases. The child's process has a port at Process + 92 and a null
CLI pointer.

The parent sends a startup message to that port. The child creates
`BCSub` and sends a 28-byte message to `BCMain` with code 4 at offset
`0x14`. The parent replies with code 6 and sends its 98-byte display
context to `BCSub`. The child receives both messages and replies to
the context message. In the context message, offset `0x14` is part
of the bitmap pointer. Compare that field as a pointer across memory
layouts rather than interpreting it as a message code.

The native probe reproduces this exchange with a cooperative scheduler
that resumes translated code on each guest stack. Its child code hunk
starts at `0x650000`, leaving room for the intro within the probe's
fixed layout. The parent and child use actual guest message fields and
queues, with the original routines deciding what to send next. The
AppKit intro viewer is still the separate title-only probe. The
integrated probe uses scripted clicks. After receiving the display
context, the child requests `GAMEDISK1:` and the parent replies through
the same Exec ports. The child then opens and reads the 63,010-byte
`bcdfo` resource into guest chip memory. The probe ends at DOS Close
(guest PC `0x6521b2`) before custom chipset setup.

The original calls DOS Read at `0x9e3d2e` and DOS Close at
`0x9e3d3a`. The two probes export the actual guest buffer as
`bcdfp-bcdfo.bin`. PUAE places it at `0x05bb58`, and the translated
probe places it at `0x05c588`. All 63,010 bytes match across these
allocations. This comparison covers the resource load. The party
screen and chipset behavior are outside the current native probe.

```sh
python3 scripts/reference.py launch 'Black Crypt.lha' --out inputs/reference \
    --frames 4101 --inputs scripts/scenarios/enter-dungeon.json \
    > inputs/reference/party-trace.log
sh scripts/probe-main.sh
cmp inputs/reference/bcdfp-bcdfo.bin inputs/main/bcdfp-bcdfo.bin
```

## Reproduce the trace

Use the PUAE core and the reference directories documented in the
[README](../README.md#emulation-reference-and-comparison). Logs, frames,
and captured memory are generated under ignored `inputs/`.

```sh
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/bcdfq BlackCrypt/data/bcdfr
python3 scripts/reference.py launch 'Black Crypt.lha' > inputs/reference/launch.log
ghidra/arek-env/bin/arek hunk load inputs/BlackCrypt/data/bcdfq \
    --base 0x9e1b58 0x057000 -o inputs/reference/title-verified
cmp inputs/reference/bcdfq-code.bin inputs/reference/title-verified_0_9e1b58.bin
cmp inputs/reference/bcdfq-data.bin inputs/reference/title-verified_1_057000.bin
```

The two comparisons matched all 5,284 code bytes and all 81,700 data
bytes. If segment addresses change, use the entry and data addresses
recorded in the trace and update the generated filenames in the checks.
