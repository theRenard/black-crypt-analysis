# Black Crypt, universal native port

> Technical terms are explained in the [glossary](docs/glossary.md).

The goal of the project is a native, cross-platform port (via SDL) of the complete
Amiga version, which includes the assets from the local WHDLoad archive and saves
to ordinary files. The first verified target is macOS Apple Silicon. For the game itself (history, sources, the files of the archive) see [the game](docs/the-game.md). The [project plan](docs/project-plan.md) lays out
the technical approach, the acceptance checks and the handoff from `bcdfp`.
The current playable path
uses the original game through PUAE. The [title probe on Android](docs/android-intro.md)
is paused.

The [Amiga research and title trace](docs/amiga-research.md) identify the first
title path in the complete WHDLoad run. The main executable is
`BlackCrypt/data/BlackCrypt`. It loads and calls `bcdfq`, which opens
`bcdfr`. The `bcdft` bootstrap described further below was verified separately.

## Port status

The dungeon engine (`bcdft`) is translated to C and runs in an SDL window
(`sh scripts/build-sdl.sh --saves DIR`): view, movement, audio, files and level
change via the staircase work in the dungeon checkpoint; starting
from scratch is still missing. See the status in [project-plan.md](docs/project-plan.md) and the
[journal](docs/diary/README.md).

## Playing the local copy on macOS

With RetroArch and its arm64 PUAE core installed, this command starts
the local archive in a game window using the existing WHDLoad and Kickstart
files. The launcher keeps configuration and saves in `inputs/play/`.

```sh
sh scripts/play-macos.sh
# Or point to an archive in a different location.
sh scripts/play-macos.sh "/path/to/Black Crypt.lha"
```

The default paths match this Mac. If needed, override `RETROARCH_APP`, `PUAE_CORE` or
`WHDLOAD_DIR`. The launcher uses emulation and opens the complete original program.
It keeps game saves in `inputs/play/save/PUAE/WHDSaves/`. The native
title prototype described further below opens its own AppKit window.

Verified in PUAE on this Mac: title, main menu, party creation, saving
to slot A and reloading that save in the dungeon. The run in the dungeon also confirms when
the original starts `bcdft`. [Notes on the full-game trace](docs/amiga-research.md#from-the-title-to-a-playable-dungeon)


## Resuming the reference dungeon

```sh
sh scripts/play-macos.sh --checkpoint inputs/checkpoints/dungeon.state \
    inputs/checkpoints/original
```

See [PUAE checkpoints and guest memory](docs/checkpoints.md) for recording,
restoring and inspecting a session from the command line.

## Native startup and party handshake

```sh
sh scripts/probe-main.sh
```

The diagnostic build runs the translated parent, the intro and the start of the
party creation module from the local archive. It writes the title and the
first main menu to `inputs/main/title.ppm` and `inputs/main/menu.ppm`.
Then it selects **Create New Party** with a scripted Intuition event.
The translated parent and child exchange the startup and display messages.
The probe ends after the child confirms the display context. The
character creation screen and the native dungeon are still under development.
See the [measured party startup](docs/amiga-research.md#party-creation-starts-in-a-separate-process).

## Native title prototype

The shared C code runs the translated `bcdfq` intro using `bcdfq` and
`bcdfr` from the local archive. It reads the graphics through the DOS bindings
and runs the original palette routines and the 96 blits
that draw the Black Crypt logo. It initializes a small host display
environment at the intro entry. The complete startup through the parent executable,
the intro audio, the interactive menu and the gameplay are outside this prototype.

### macOS arm64

```sh
sh scripts/probe-intro.sh --show
```

This builds and opens `inputs/intro/black-crypt`, which shows the title
in an AppKit window. Omit `--show` for a command-line run. Both entry
points write `inputs/intro/frame.ppm` and `inputs/intro/raven.ppm`.

The title matches the PUAE reference on all 64,000 pixels after cropping
the borders and removing the horizontal pixel doubling. With Pillow installed,
reproduce the comparison after generating the [reference frame](#reference-emulation-and-comparison).

```sh
python3 - <<'PY2'
from PIL import Image, ImageChops

native = Image.open("inputs/intro/frame.ppm").convert("RGB")
original = Image.open("inputs/reference/original-title.png").crop((40, 18, 680, 218))
original = original.resize((320, 200), Image.Resampling.NEAREST).convert("RGB")
if ImageChops.difference(native, original).getbbox() is not None:
    raise SystemExit("Native title differs from PUAE")
print("64,000 pixels match")
PY2
```

## Input

The local WHDLoad archive passed the 7-Zip integrity check. Keep the game files in the ignored `inputs/` directory and the local Ghidra projects in `ghidra/`.

```sh
7zz t "/path/to/Black Crypt.lha"
7zz l "/path/to/Black Crypt.lha"
```

| Archive member | Observation |
| --- | --- |
| `BlackCrypt/data/BlackCrypt` | 12,700 bytes. Amiga Hunk header. Contains references to `bcdft`, `dos.library`, `graphics.library` and `intuition.library`. |
| `BlackCrypt/data/bcdft` | 85,684 bytes. Amiga Hunk header. Loaded and started by the main executable. |
| `BlackCrypt/BlackCrypt.Slave` | 5,896 bytes. Amiga Hunk header and WHDLoad signature. |

## Startup findings

Both executables were imported successfully with the Ghidra 12.0.1 Amiga Hunk loader. The addresses below come from that import of `BlackCrypt`.

- The `bcdft` string at `0x00220540` is referenced at `0x0021f0e8` and `0x0021f6b0`. Both sites call the helper at `0x0021f9d2`.
- At `0x0021f9f0` the helper passes the file name in `D1` to `dos.library/LoadSeg`. If loading succeeds, it passes the returned segment list in `D3` to `dos.library/CreateProc` at `0x0021fa1c`, with priority 0 and a 4 KiB stack.
- The [CreateProc autodoc](https://developer.amigaos3.net/autodocs/dos.library/CreateProc.html) specifies that execution starts from the first hunk of the segment list. The entry point and the parent-side message exchange are described further below.

The local Ghidra project is `ghidra/projects/BlackCrypt.gpr`. These findings come from static analysis.

### Child startup and message exchange

```mermaid
flowchart LR
    A["BlackCrypt"] -->|"LoadSeg and CreateProc"| B["bcdft · 80-byte entry hunk"]
    B -->|"Indirect call"| C["bcdft · second code hunk"]
    A -->|"PutMsg to the child port"| D["Child message port"]
    A -->|"WaitPort then GetMsg"| E["Parent receive port"]
```

The addresses are those of the Ghidra import. The two programs use separate address spaces in Ghidra, so their addresses may overlap.

| Program and address | Static observation |
| --- | --- |
| `bcdft` · `0x0021f00e` | Indirectly calls a second code hunk. The helper at `0x0021f03c` walks the segment list and converts AmigaDOS BPTRs to byte addresses. |
| `bcdft` · `0x00251ad0` | The second code hunk reads the large data hunk and contains a loop that adds the segment bases to the offsets in memory. It is a hint of runtime relocation. |
| `bcdft` · `0x0021f01e` | Calls `exec.library/FreeMem` in a loop after the second code hunk returns. |
| `BlackCrypt` · `0x0021fa58` | Calls `exec.library/PutMsg` with the port returned by `CreateProc`. |
| `BlackCrypt` · `0x0021f9aa`, `0x0021f9bc` | Calls `WaitPort` and `GetMsg` on the parent's receive port. The startup helper then checks a 16-bit value at offset `0x14` of the received message. |

The large data hunk is 84,976 bytes in the Ghidra import. Its encoding and the entry point of the code prepared at runtime remain to be verified. The child-side code that handles the startup message has yet to be located.

[Exec library vector table](https://arisamiga.github.io/amiga-bootcamp/14_references/exec_lvo_table/)

### Native translation experiment

Amiga RE Kit 1.11.2 translated a synthetic three-instruction 68000 program to C. Clang produced an arm64 Mach-O executable, which was run and left the expected value of 43 in D0.

For the local `bcdft` input, the kit read all seven hunks. Its deep signature scan found no verified Bytekiller or Atomik blocks.

Translating the bootstrap required explicit targets for six indirect calls and an external declaration for the Amiga Exec `FreeMem` call. With these annotations, the kit generated C for 389 instructions across five entries. Clang compiled it into an arm64 Mach-O object. The object still needs an Amiga runtime binding for `FreeMem`. The process environment, the unpacked entry point and the startup screen remain to be verified.

[Amiga RE Kit](https://github.com/smikes75/amiga-re-kit)

## Reproducible bootstrap probes

The child bootstrap now runs as translated C on macOS arm64. The probe builds
a synthetic AmigaDOS segment list from the seven hunks of the local `bcdft`.
It runs the unpacker, keeps the memory passed to `FreeMem` for inspection, and
captures its control handoff. A second probe translates the relocated entry and runs it
through the initial startup code up to the first unsupported call on this path.

Run from the repository root with Amiga RE Kit 1.11.2, Python 3.11+, 7-Zip
(`7zz`, if you need to extract the archive) and Apple Clang. Use `AREK` to override
the Kit's local executable if needed.

```sh
# If the archive is elsewhere, extract only bcdft before running the probe.
# 7zz x -y -oinputs "/path/to/Black Crypt.lha" BlackCrypt/data/bcdft
mkdir -p inputs/bootstrap
sh scripts/probe-bootstrap.sh > inputs/bootstrap/probe.log 2>&1

# To rerun the two macOS Mach-O executables after generation:
inputs/bootstrap/probe inputs/bootstrap/before.bin inputs/bootstrap/after.bin
inputs/bootstrap/probe-startup inputs/bootstrap/before.bin
```

The script generates both C translations and a diagnostic ADF in the
ignored `inputs/` directory. The ADF starts the original 68000 bootstrap with the
same segment addresses, data and address registers zeroed (except A7) and
the same synthetic Exec base as the C host. Its Exec `FreeMem` veneer returns immediately
so the relocated hunks can be inspected.

### Reference emulation and comparison

The complete WHDLoad archive and the diagnostic ADF were run separately in PUAE.
Use the local arm64 PUAE core and copy your Kickstart and WHDLoad files
into the ignored reference directory. The script defaults to the path
of the installed RetroArch core, with `--core` to override it. The bootstrap
capture checks the core build hash because it uses the core's internal 68000
registers and opcode dispatcher.

```sh
whd="$HOME/Documents/RetroArch/saves/PUAE/WHDLoad"
ref=inputs/reference
mkdir -p "$ref/system" "$ref/save"
cp -R "$whd" "$ref/save/"
cp "$whd/Devs/Kickstarts/kick40068.A1200" "$ref/system/kick40068.A1200"
cp "$whd/Devs/Kickstarts/kick40068.A1200" "$ref/system/kick31.rom"
cp "$whd/Devs/Kickstarts/kick34005.A500" "$ref/system/kick34005.A500"
cp "$whd/Devs/Kickstarts/kick34005.A500" "$ref/system/kick13.rom"
python3 scripts/reference.py title "Black Crypt.lha" > "$ref/title.log"
python3 scripts/reference.py bootstrap inputs/bootstrap/bootstrap.adf > "$ref/bootstrap.log"
python3 - <<'PY'
from pathlib import Path

native = Path("inputs/bootstrap/after.bin").read_bytes()
for address, length in ((0x021000, 166676), (0x04A000, 40808), (0x055000, 4)):
    emulated = Path(f"inputs/reference/capture-{address:06x}.bin").read_bytes()
    if len(emulated) != length or emulated != native[address:address + length]:
        raise SystemExit(f"Divergence in hunk at {address:06x}")
    print(f"{address:06x}: {length} bytes match")
PY
```

In the diagnostic ADF, PUAE captured the `RTS` at `0x02003a` with
`A7 = 0x01f000` and all other data/address registers at zero, then observed
`PC = 0x021000`. The first instruction at the destination is
`JMP $04911a.l`. All 207,488 bytes of the three compared hunks match
the C run. The emulator trace was taken in the environment of the
diagnostic ADF. The WHDLoad run separately produced `original-raven.png` and
`original-title.png` at frames 400 and 1450 respectively. They are the
visual references for a future native run.

[PUAE core documentation](https://docs.libretro.com/library/puae/)

### Platform status

| Platform | Verified | To do |
| --- | --- | --- |
| macOS Apple Silicon | Both arm64 diagnostic executables of the child bootstrap were run. The startup probe reached `exec.library/FindTask` at `0x04924a` with `A1 = 0`. | Amiga process and message port state, parent execution, AmigaOS calls and hardware up to rendering, and native capture. |
| Android arm64-v8a | Both child bootstrap diagnostics were cross-linked as Android AArch64 PIE executables with NDK r30 and minimum API 21. | Running the child bootstrap diagnostic on Android hardware. |

```sh
# Use aarch64-linux-android21-clang from your local NDK.
ndk_clang=/opt/homebrew/share/android-ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin/aarch64-linux-android21-clang
"$ndk_clang" -std=c11 -O2 -I inputs/bootstrap scripts/probe-bootstrap.c \
    -o inputs/bootstrap/probe-android
"$ndk_clang" -std=c11 -O2 -I inputs/bootstrap -DSTARTUP scripts/probe-bootstrap.c \
    -o inputs/bootstrap/probe-startup-android
```

To continue the isolated experiment on `bcdft`, resume from the translated
`FindTask(NULL)` call. The relocated code examines
offset `0xac` of the returned process and, in one branch, uses the embedded message port
at offset `0x5c`. Reconstruct the process state at this call in the
parent/child run before implementing it. The current probe provides a
synthetic `dos.library` handle and a probe-limited allocation arena.
The native intro prototype described above reaches the title without running this child bootstrap.
