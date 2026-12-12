# Black Crypt on Apple Silicon

## Deliverable

Build `Black Crypt.app` for macOS Apple Silicon, playable from cold
launch through the ending. Build the app locally from the user's
`Black Crypt.lha` and bundle the original graphics, audio and game data
inside it. Once built, the app must launch without the archive alongside
it. Keep the source archive, ROMs, extracted assets and assembled app
outside Git. Android is paused.

The requirement is functional parity. Match the rules, content,
progression and controls of the Amiga release. Use macOS facilities for
display, audio, input and filesystem access where appropriate. PUAE is
the reference for behavior. Pixel, register and memory comparisons help
diagnose specific differences. Acceptance depends on whether differences
affect gameplay.

Expose the original save slots through the game's menus. Back the save
operations with ordinary writable files on macOS, in a per-user
application data directory separate from the archive and build output.
A save must survive closing and relaunching the executable. Verify
creation, overwrite, load and failure handling, including preservation
of the previous save if writing a replacement fails. Cross-platform save
import is a separate question.

## Technical approach

1. **Inventory the local release.** Record the archive fingerprint and
   identify executable hunks, entry points, overlays, relocations and
   data files. Record each module's coverage and any unresolved dynamic
   entries. Use Ghidra and PUAE traces to resolve ambiguous control flow.
2. **Choose the approach using evidence from the existing probes.**
   Compare mechanical translation, targeted adaptation and a hybrid
   approach using module coverage, runtime dependencies and differential
   tests. Reuse Amiga RE Kit where translation preserves behavior.
   Record why a subsystem is translated or adapted and keep its build
   reproducible.
3. **Provide a reusable runtime.** Reuse verified support for guest
   memory, timing and chipset behavior. Model the AmigaOS calls the
   program actually uses and connect display, input, audio and file
   operations to macOS. Report unsupported operations with the guest PC,
   module and call context, and retain enough state to reproduce them.
4. **Verify in parallel with implementation.** Use deterministic input
   replays, saved states and register, RAM, frame and audio captures in
   PUAE. Compare equivalent execution points. Use the existing startup
   and party probes as regression tests. Organize implementation around
   module coverage and runtime interfaces. Record intentional host
   adaptations separately from discrepancies.

## Public references

- DMMac is the closest comparison. It documents an Amiga dungeon
  crawler port on Apple Silicon, with differential tests against
  original 68000 routines and tests for rendering, saves and mechanics.
  [DMMac engineering notes](https://github.com/peterkmet/dmmac#engineering)
- N64Recomp and Zelda 64: Recompiled show the architecture in practice:
  a reusable translator, runtime services, a host renderer and a locally
  supplied game image. Apply the separation of responsibilities to the
  Amiga toolchain. [N64Recomp](https://github.com/N64Recomp/N64Recomp),
  [Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp)
- Amiga RE Kit is already installed locally. Its method covers
  HUNK relocation, 68000-to-C translation, analysis of indirect jumps
  and verification against emulator captures.
  [Amiga RE Kit method](https://github.com/smikes75/amiga-re-kit/blob/main/docs/METHOD.md)

## Acceptance on a physical Apple Silicon Mac

- Build `Black Crypt.app` from documented commands and verify the
  Mach-O is arm64. Verify the app launches with the original assets in
  its bundle and the source archive stored elsewhere.
- Launch the executable from a clean session and use real input to
  create a party and enter the dungeon.
- Play through the campaign and reach the original ending. Exercise
  controls, movement, inventory, items, combat, spells, level transitions,
  graphics and audio. Compare representative replays and game state
  against PUAE for the same archive.
- Save during play, quit, reopen and load. Verify that party, inventory,
  position and game progress survive the round trip, including after
  overwriting a slot.
- Keep the reproducible commands, test scenarios and status in the
  repository. Keep game files, ROMs, generated translations, memory
  dumps, captures and saves outside Git. Distinguish build-only evidence
  from execution and gameplay verified on the Mac.

## Last verified prototype

Run `sh scripts/probe-main.sh` to execute the translated parent, intro
and party module together. The game code handles the scripted menu
selection, starts the party process, and creates and consumes the
messages. The host supplies the display, DOS bindings, input fixtures
and cooperative scheduling. The child receives the display context, requests the `GAMEDISK1:`
volume and reads all 63,010 bytes of `bcdfo`. The current probe ends
after closing the resource at guest PC `0x6521b2`. The next original
hardware setup routine is at `0x65222e` in the probe's relocation.

The original Character Generation screen is now available as a
restorable PUAE checkpoint, with CPU registers and memory dumps. Use the
[measured startup and message exchange](amiga-research.md) and the
[checkpoint workflow](checkpoints.md) as references.

## Resume from this checkout

- Read the [README](../README.md) and run `git status --short` before
  editing. The checkout already contains uncommitted project files.
  Keep the local evidence under `inputs/`. Do not commit, push or
  publish without Daniele's explicit request.
- Run `sh scripts/probe-main.sh` and reproduce the documented PUAE
  trace. The last comparison matched all 63,010 guest bytes of
  `bcdfo`. The PUAE buffer was at `0x05bb58` and the ARM64 probe's
  guest buffer was at `0x05c588`. The local evidence is in
  `inputs/checkpoints/bcdfp-read.zLMIdkuj/` and
  `inputs/main/bcdfp-bcdfo.bin`.
- Continue from the existing probe's deliberate stop at DOS Close.
  The first unresolved native behavior is the graphics setup leading
  to the party screen. Use the original checkpoint at frame 2,900 as
  the screen reference and check guest state at equivalent execution
  points. The existing ARM64 probe verifies the load boundary.
- Use party creation and entry into `bcdft` as integration milestones.
  Continue through real input, audio, dungeon progression, saves,
  reloads and the ending. Report meaningful results and first
  divergences. Stop only for a concrete blocker requiring Daniele's
  intervention, with the last successful check and where to resume.
