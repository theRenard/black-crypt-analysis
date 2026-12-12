# Amiga reverse engineering and the path to the Black Crypt title

> Technical terms are explained in the [glossary](glossary.md).

## What the Amiga projects teach

- **Turrican II.** The Amiga RE Kit playbook describes how to trace the boot
  chain, compare every unpacked stage against the emulator's RAM, and then translate
  the resident code and the overlays. A comparison that starts from a captured state can
  miss startup defects, because the capture already contains the initialized state.
  Black Crypt, too, must be verified starting from a cold boot.
  [Amiga RE Kit rebuild playbook](https://github.com/smikes75/amiga-re-kit/blob/main/docs/REBUILD-PLAYBOOK.md)
- **Superfrog.** The Kit credits this work with the Hunk reader and the
  byte-level comparison tools. For Black Crypt, use the real segment bases
  read from the emulated segment list, relocate the local hunks to those
  addresses, and compare code and data before using them as input to the
  translation. The two hunks can be very far apart in guest memory.
  [Amiga RE Kit module provenance](https://github.com/smikes75/amiga-re-kit#modules)
- **Ambermoon.** The analysis of the original code documents a workflow with Ghidra and FS-UAE
  for mapping live addresses back to the loaded module.
  Ambermoon.net is a C# reimplementation that offers useful examples of how to
  document data formats and game behavior. The method that applies here is
  to correlate a known point of the original runtime with the local disassembly.
  [Reverse engineering guide](https://github.com/kermitfrog/Amiga-Re-Engineering)
  · [Research on the original game](https://github.com/Pyrdacor/Ambermoon)
  · [C# implementation](https://github.com/Pyrdacor/Ambermoon.net)

## What this archive contains

`Black Crypt.lha` is an LHA archive that contains a file-based WHDLoad
installation. Extract the members before classifying them. The Workbench icon
specifies WHDLoad as the tool and sets `SLAVE=BlackCrypt.Slave`.
The slave is a WHDLoad loading and patching module. The game directory contains
five files with valid Amiga Hunk executable headers, verified with Amiga RE Kit:
`BlackCrypt`, `bcdfp`, `bcdfq`, `bcdft` and `bcdfu`. The file names alone
do not indicate the startup order. The public WHDLoad page documents this installation
and its dependency on Kickstart 1.3.
[Black Crypt WHDLoad install](https://www.whdload.de/games/BlackCrypt.html)
· [WHDLoad programming documentation](https://www.whdload.de/docs/en/howto.html)

The local archive has SHA-256
`b858537c2515e6f793136f72d7024e0c4d2fe9062a9e359a3e0d7af1d7f6c82e`.

## Run verified up to the title

A complete PUAE run of the WHDLoad archive recorded this sequence. Frame
numbers may vary between runs. The addresses are guest runtime addresses.

| Event | Location | Observation |
| --- | --- | --- |
| WHDLoad installs the game under Kickstart 1.3 | `0x9fe29e` | `LoadSeg("BlackCrypt")` |
| The main executable starts | `0x9ddec0` | Entry of `BlackCrypt/data/BlackCrypt` |
| The main executable loads the intro | `0x9de9c4` | `LoadSeg("bcdfq")`, at the first code hunk + `0xb04` |
| The main executable calls the intro | `0x9de9ec` | `JSR (A1)` at hunk + `0xb2c`, target `0x9e1b58`, argument `A0 = 0x9e0ff4` |
| The intro opens a data file | `0x9e1ee6` | `Open("bcdfr")` from the code hunk of `bcdfq` |
| PUAE produces the reference frames | Frames 400 and 1450 | Raven credits and the Black Crypt title |

In the run up to the title, no call that loads `bcdft` was observed up to frame 1450.
This establishes the path for this archive and for the no-input scenario.
The earlier experiment on `bcdft` remains a bootstrap test verified
in a synthetic environment. In addition, the local WHDLoad slave
has a patch routine at code offset `0x1338` that replaces a matching `bcdft`
bootstrap handoff with a jump to slave code. The isolated ADF test
does not have this patch.

The native title probe now runs the `bcdfq` intro through its
palette changes and 96 blits. The 320×200 result matches PUAE pixel for
pixel. It uses a display state initialized by the host at the intro entry.

The full trace of the archive records the state at entry and every distinct A6-relative
library call site in the parent before it calls `bcdfq`. In the recorded
run, startup begins with Exec's `OldOpenLibrary("dos.library")` at
`0x9e07aa`, `AllocMem` at `0x9e0802` and `FindTask` at `0x9e086c`.
The later calls set up files, graphics and Intuition. `LoadSeg("bcdfq")`
stays at `0x9de9c4`. The loader below reproduced the 12,496 bytes of code
and the 360 bytes of data of the parent at entry.

```sh
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/BlackCrypt
ghidra/arek-env/bin/arek hunk load inputs/BlackCrypt/data/BlackCrypt \
    --base 0x9ddec0 0x9e0f98 0x9e1108 -o inputs/reference/live-parent
cmp inputs/reference/blackcrypt-code.bin inputs/reference/live-parent_0_9ddec0.bin
cmp inputs/reference/blackcrypt-data.bin inputs/reference/live-parent_1_9e0f98.bin
```

## From the title to a playable dungeon

A second PUAE run tried **Create New Party**, **Enter Crypt** and
**Save As Game A**. After clicking the start prompt, it reached the
dungeon with the party, inventory and movement controls visible. A new
emulator session loaded the same slot and returned to the dungeon. The
test used its own save directory. This extended trace observed
`LoadSeg("bcdft")` at `0x9de8b0`, after the party was saved and before the
dungeon appeared. Its offset in the parent's code hunk is `0x09f0`.
It is part of the startup of the complete game up to gameplay.

For the native macOS build, the milestones are:

1. Run the translated parent from its entry up to the title path already
   verified. Compare the library calls and the intro arguments against PUAE.
2. Run the menu and party creation, then start the translated `bcdft`
   process with the Exec message exchange measured on entering the dungeon.
3. Compare a sequence in the dungeon with the original, covering movement, inventory, combat,
   audio and a complete save/load cycle. Extend the
   comparisons to the entire campaign and to the ending before considering
   the native game complete.

## Party creation starts in a separate process

The recorded click in the menu selects **Create New Party**. In the complete
original run, the main executable calls `LoadSeg("bcdfp")` at `0x9de8b0` and creates
the **BC Game** process with a 4 KiB stack at `0x9de8dc`. PUAE captured
the child's entries at `0x9e1b88` (code), `0x9e71a0` (data), `0x9e12a8`
(BSS). All 25,756 bytes of code and data matched the local file relocated to
those bases. The child process has a port at Process + 92 and a null
CLI pointer.

The parent sends a startup message to that port. The child creates
`BCSub` and sends `BCMain` a 28-byte message with code 4 at offset
`0x14`. The parent replies with code 6 and sends `BCSub` its 98-byte display
context. The child receives both messages and replies to the
context message. In the context message, offset `0x14` is part of the
bitmap pointer. Compare that field as a pointer across different memory
layouts instead of interpreting it as a message code.

The native probe reproduces this exchange with a cooperative scheduler
that resumes the translated code on each guest stack. The child's code hunk
starts at `0x650000`, leaving room for the intro within the probe's fixed
layout. Parent and child use real guest message fields and queues,
and it is the original routines that decide what to send next. The
AppKit viewer of the intro is still the separate title-only probe. The
integrated probe uses scripted clicks. After receiving the display
context, the child requests `GAMEDISK1:` and the parent replies through
the same Exec ports. The child then opens and reads the 63,010-byte `bcdfo` resource
into the guest's chip memory. The probe stops at DOS Close
(guest PC `0x6521b2`) before the custom chipset setup.

The original calls DOS Read at `0x9e3d2e` and DOS Close at
`0x9e3d3a`. The two probes export the real guest buffer as
`bcdfp-bcdfo.bin`. PUAE places it at `0x05bb58` and the translated probe
at `0x05c588`. All 63,010 bytes match between these
allocations. This comparison covers the loading of the resource. The party
screen and the chipset behavior are outside the current native probe.

```sh
python3 scripts/reference.py launch 'Black Crypt.lha' --out inputs/reference \
    --frames 4101 --inputs scripts/scenarios/enter-dungeon.json \
    > inputs/reference/party-trace.log
sh scripts/probe-main.sh
cmp inputs/reference/bcdfp-bcdfo.bin inputs/main/bcdfp-bcdfo.bin
```

## Reproducing the trace

Use the PUAE core and the reference directories documented in the
[README](../README.md#reference-emulation-and-comparison). Logs, frames
and captured memory are generated under `inputs/`, which is ignored.

```sh
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/bcdfq BlackCrypt/data/bcdfr
python3 scripts/reference.py launch 'Black Crypt.lha' > inputs/reference/launch.log
ghidra/arek-env/bin/arek hunk load inputs/BlackCrypt/data/bcdfq \
    --base 0x9e1b58 0x057000 -o inputs/reference/title-verified
cmp inputs/reference/bcdfq-code.bin inputs/reference/title-verified_0_9e1b58.bin
cmp inputs/reference/bcdfq-data.bin inputs/reference/title-verified_1_057000.bin
```

The two comparisons matched on all 5,284 bytes of code and all 81,700 bytes
of data. If the segment addresses change, use the entry and data addresses
recorded in the trace and update the generated file names in the checks.
