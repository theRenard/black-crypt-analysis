# Black Crypt, universal native port

> Technical terms are explained in the [glossary](glossary.md).

## Expected result

Produce a native, cross-platform port, playable from a cold start
to the ending. The core of the game must not depend on an operating
system: display, audio, input and files go through [SDL](glossary.md#sdl),
so the same code runs on macOS, Windows, Linux and, in the future,
Android and iOS. macOS Apple Silicon (`Black Crypt.app`) is the first verified
target. The app must be built locally from the user's
`Black Crypt.lha` and must include the original graphics,
audio and game data inside it. Once built, the app must
start without the archive next to it. The source archive, the ROMs, the extracted
assets and the assembled app stay out of Git. Android is paused.

The requirement is functional parity: rules, content, progression and
controls must match the Amiga version. For display, audio, input
and filesystem access, SDL is used, with no platform-specific calls
in the core. PUAE
is the reference for behavior. Comparisons of pixels, registers and
memory help diagnose specific differences. Acceptance
depends on how much the differences affect gameplay.

The original save slots must be exposed through the game's menus.
Save operations rely on ordinary writable files,
in a per-user application data directory (on SDL, `SDL_GetPrefPath`), separate
from the archive and from the build output. A save must survive
closing and restarting the executable. Creation,
overwriting, loading and error handling must be verified, including
keeping the previous save if writing the new one
fails. Importing saves from other platforms is a
separate matter.

## Technical approach

1. **Inventory the local release.** Record the archive's
   fingerprint and identify executable hunks, entry points, overlays,
   relocations and data files. Note the coverage of each module and any
   unresolved dynamic entries. Use Ghidra and PUAE traces to
   clarify ambiguous control flow.
2. **Choose the approach based on the evidence from the existing probes.**
   Compare mechanical translation, targeted adaptation and a hybrid
   approach, using module coverage, runtime dependencies and differential
   tests. Reuse Amiga RE Kit where translation preserves
   behavior. Note why a subsystem is translated or
   adapted and keep its build reproducible.
3. **Provide a reusable runtime.** Reuse the support already verified
   for guest memory, timing and chipset behavior. Model the
   AmigaOS calls that the program actually uses and connect display,
   input, audio and file operations to SDL. Report unsupported
   operations with the guest PC, module and call context, keeping
   enough state to reproduce them.
4. **Verify in parallel with the implementation.** Use deterministic
   input replays, saved states and captures of registers, RAM,
   frames and audio in PUAE. Compare equivalent execution points.
   Use the existing startup and party probes as regression tests.
   Organize the implementation around module coverage and runtime
   interfaces. Note intentional host adaptations
   separately from discrepancies.

## Public references

- DMMac is the closest comparison. It documents the port of an Amiga dungeon
  crawler to Apple Silicon, with differential tests against the original
  68000 routines and tests on rendering, saves and mechanics.
  [DMMac engineering notes](https://github.com/peterkmet/dmmac#engineering)
- N64Recomp and Zelda 64: Recompiled show the architecture in practice:
  a reusable translator, runtime services, a host renderer and
  a locally provided game image. The same separation of
  responsibilities should be applied to the Amiga toolchain.
  [N64Recomp](https://github.com/N64Recomp/N64Recomp),
  [Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp)
- Amiga RE Kit is already installed locally. Its method covers
  HUNK relocation, 68000-to-C translation, indirect jump analysis
  and verification against emulator captures.
  [Amiga RE Kit method](https://github.com/smikes75/amiga-re-kit/blob/main/docs/METHOD.md)

## Acceptance on a physical Apple Silicon Mac

- Build `Black Crypt.app` with documented commands and verify that the
  Mach-O is arm64. Verify that the app starts with the original assets
  in the bundle and the source archive kept elsewhere.
- Start the executable from a clean session and, with real input, create
  a party and enter the dungeon.
- Play the campaign to the original ending. Exercise
  controls, movement, inventory, objects, combat, spells,
  level transitions, graphics and audio. Compare representative replays and game
  state with PUAE on the same archive.
- Save during the game, quit, reopen and load. Verify that
  party, inventory, position and progress survive the full round trip,
  even after overwriting a slot.
- Keep the reproducible commands, the test scenarios and the
  state in the repository. Keep game files, ROMs, generated translations, memory
  dumps, captures and saves out of Git. Distinguish build-only evidence
  from execution and gameplay verified on the Mac.

## Latest verified prototype

Run `sh scripts/probe-main.sh` to execute the translated parent, the intro
and the party module together. The game code handles the scripted
selection in the menu, starts the party process, and creates and
consumes the messages. The host provides display, DOS bindings, input
fixtures and cooperative scheduling. The child receives the display context,
requests the `GAMEDISK1:` volume and reads all 63,010 bytes of `bcdfo`.
The current probe ends after closing the resource at guest PC
`0x6521b2`. The next original hardware setup routine is at
`0x65222e` in the probe's relocation.

The original Character Generation screen is now available as a
restorable PUAE checkpoint, with CPU registers and memory dumps.
As a reference use the [measured startup and message exchange](amiga-research.md)
and the [checkpoint workflow](checkpoints.md).

## Dungeon engine status (`bcdft`)

The engine is translated to C from the memory of the dungeon PUAE checkpoint and runs
inside an SDL frontend (`scripts/build-sdl.sh`, about 8 seconds at `-O0`).
What works: the view identical to PUAE over the whole screen, a 50 Hz game loop,
turning, moving forward and clicks on the panel, audio on Paula's 4 channels (not
listened to nor compared), files and saves on SDL (`--saves`, `--data`), and the
level change from the staircase (49,23) with a minimal native parent process.
Missing: the panel text (parent command 10), parent commands 0, 1, 8, 9,
the comparison with PUAE of level 2 and of the audio, saving, real
mouse and keyboard via registers, and starting from scratch (menu, party
creation) without a checkpoint. Details in [engine-layout.md](engine-layout.md)
and in the [journal](diary/README.md).

## Resuming from this checkout

- Read the [README](../README.md) and run `git status --short` before
  modifying anything. The checkout already contains uncommitted project files.
  Keep local evidence under `inputs/`. Do not commit, push or
  publish without an explicit request from Daniele.
- Run `sh scripts/probe-main.sh` and reproduce the documented PUAE
  trace. The last comparison found all 63,010 guest bytes of `bcdfo`
  matching. The PUAE buffer was at `0x05bb58` and the
  guest buffer of the ARM64 probe was at `0x05c588`. The local evidence is
  in `inputs/checkpoints/bcdfp-read.zLMIdkuj/` and
  `inputs/main/bcdfp-bcdfo.bin`.
- Continue from the intentional stop of the existing probe at the DOS Close.
  The first unresolved native behavior is the graphics setup that leads
  to the party screen. Use the original checkpoint at frame 2,900
  as the reference for the screen and check the guest state at equivalent
  execution points. The existing ARM64 probe verifies the loading
  boundary.
- Use party creation and the entry into `bcdft` as integration
  milestones. Continue with real input, audio, dungeon
  progression, saves, reloads and the ending. Report significant results
  and the first divergences. Stop only for a concrete blocker
  that requires Daniele's intervention, stating the last successful
  check and where to resume from.

For the dungeon engine: read the latest entry of the [journal](diary/README.md)
and [engine-layout.md](engine-layout.md), then run
`sh scripts/translate-engine.sh` (about 15 seconds) and
`sh scripts/build-sdl.sh --saves DIR`, with a copy of the WHDLoad saves
in `DIR`. Next steps: draw the parent's text, understand its other
commands and compare with PUAE.
