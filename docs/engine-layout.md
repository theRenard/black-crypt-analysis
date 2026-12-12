# Engine structure: game logic in C and a hardware layer in assembly

> Technical terms are explained in the [glossary](glossary.md).

Static analysis of the decompressed `bcdft` engine image
(`inputs/bootstrap/relocated.bin`, 166,676 bytes, base `$21000`).
Reproduce with `python3 scripts/engine-survey.py`. The image comes from
the synthetic run of the bootstrap and was compared against PUAE's
memory (see [Comparison with PUAE](#comparison-with-puae)).

## Structure

| Range | Contents |
| --- | --- |
| `$21000`–`$3b710` | Compiled C: 198 `LINK` prologues. 98 are reached by the static flow; the others are presumably called through function pointers. |
| `$3b710`–`$3eae4` | Strings and tables (90% printable): object names, messages. |
| `$3eae4`–`$49b14` | Hand-written assembly: arguments in registers, `MOVEM` prologues, `A6 = $DFF000`. |

It matches Rick Johnson's 2003 description: game logic in
C, with Ben Gokey's 68000 layer for drawing, blitting and sound.

## The hardware layer

- **Takeover:** `$3eed0` saves the operating system state, disables
  interrupts and DMA, installs its own level 2 and 3 vectors and configures
  the CIAs. `$3ef7a` restores everything.
- **Frame interrupt:** `$3f928` runs 11 tasks on every vertical blank,
  chained with `PEA`/`RTS`. They handle copper list updates,
  palette, input (CIA, mouse), timers and audio.
- **Audio:** `$3fef0` starts samples on Paula's 4 channels from
  a per-channel trigger table. They look like sound effects, not a music
  player.
- **Blitter:** 294 register writes in about 25 routines. They draw
  walls, objects, sprites and text.
- **Input:** `$407dc` reads the fire button; `$404e2` and `$40008`
  handle keyboard and mouse.

## Interface numbers

| Measure | Value |
| --- | --- |
| Assembly routines reached | 207 (6,298 instructions) |
| Assembly entry points called from C | 120 |
| Routines that access the hardware directly | 39 (2,112 instructions) |
| Hardware accesses | blitter 294, DMA/interrupt 59, CIA 10, copper 5, audio 1 block |

## Consequences for the port

Only the 39 hardware routines need a replacement for macOS. They
fall into five families: blitter drawing, display (copper,
palette, bitplanes), audio triggers, input and interrupts/timing. Everything
else, that is the C logic and the assembly that merely computes, can
go through automatic translation.

The 120 C→assembly entry points are the boundary to trace in PUAE:
argument registers, buffers and effects on the screen.

## Comparison with PUAE

Reproduce it like this, starting from the dungeon checkpoint
([workflow](checkpoints.md)):

```sh
d=inputs/checkpoints/dungeon-mem
mkdir -p $d && cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save $d/
python3 scripts/reference.py session 'Black Crypt.lha' --out $d \
    --load-state inputs/checkpoints/dungeon.state --frames 1 \
    --memory 0:0x200000 --memory 0x980000:0x80000
python3 scripts/compare-engine.py $d
```

- In the checkpoint the engine is at `$057100`, not at `$021000`: all the
  absolute addresses of the probe are shifted by `$36100`.
- 97.08% of the bytes match. The differences are 32-bit relocations
  (address + `$36100`), 81 bytes in the C with the `$08` → `$00` pattern and
  1,504 bytes in the assembly, in groups (the largest: 1,400 bytes at
  `$4323c`).
- The 81 bytes in the C are always the extension word of a `move.l
  (d,a0,d0.w)`, where bit 11 (long index) is cleared in PUAE: it looks like a
  WHDLoad slave patch (the index uses only the low word). To be
  confirmed by reading the slave.
- The groups in the assembly look like variables written at runtime inside
  the image, not modified code. To be confirmed.
- Texts: no differences.

Consequence: for the port, use the image **as it is in PUAE** (with the
patches), not the synthetic one, or apply the patches.

## Translation to C

`sh scripts/translate-engine.sh` translates the engine **as it is in PUAE**
(`$057100`–`$07fc14`, with the patches) into `inputs/engine/engine.c` with
`arek recomp`. The script works in passes: every rejection by `arek recomp`
lists the frontiers, `scripts/engine-flow.py` resolves them and the process repeats.

| Frontier | How it is resolved |
| --- | --- |
| Compiler switch (`cmpi` + word table + `jmp d(pc,d0)`) | 16 tables read from RAM, passed to `--indirect` |
| `jsr (a0)`, `jmp (a0)`, `jsr (0,a0,d0)` | 5 sites resolved at runtime (`--dynamic`) |
| `jsr (-N,a6)` | 24 library calls, each a `lib_mN` stub |

Entry points: every `LINK` prologue plus the 783 code pointers
found by `arek roots` (893 in all).

Result: 161,558 lines of C, 3 passes. It compiles (about 26 seconds) and
links with `scripts/engine-stubs.c`, whose stubs for now stop with a
message. The kit's runtime already contains the blitter and the custom registers:
there is no need to rewrite them. `scripts/engine-smoke.c` loads the checkpoint's
RAM and checks the code in memory; **it does not yet execute anything of the
engine**, so the translation is unverified.

The stubs share the displacement number across libraries (for example
`-30` is `Supervisor` in exec and `Open` in dos): the real runtime will have to
look at `a6`.

## First dungeon frame

`scripts/engine-frame.c` (compiled by `translate-engine.sh`) loads the checkpoint's
RAM (chip and slow RAM) into the translated engine, zeroes the view
in the drawing buffer and calls `f_059e46`, the C routine that draws
the view (`link a5,#-42`, one word argument, calls `$7a1a0` to clear and then
the drawing routines). It must be called with `a4 = $9e9c06` (the base of the
C data, written by `lea $9e9c06,a4` at `$07f298`) and with a valid stack.

The double buffer lives in the assembly's variables (`a5 = $9ebb70`, read
from `$077a9e`): `(1124,a5)` points to the plane table being drawn into
(`$105b0`…), `(1128,a5)` to the visible one (`$1c130`…).

Result with argument `1`, comparing with the PUAE frame
(`python3 scripts/frame-image.py inputs/engine inputs/checkpoints/dungeon-mem OUT.png`):

- the routine returns with a balanced stack, in about 1.17 million
  cycles;
- **all 64,000 pixels of the screen match PUAE**: walls,
  ceiling, floor, the object on the floor, the left strip,
  panels and character bar (the latter are not redrawn by
  this routine, but stay the same);
- the drawing uses few blits (36 in all) for the masked shapes; most of the
  view is copied by the CPU.

**A bug in the kit's runtime, found and fixed.** In the first
version the object and a 16-pixel strip on the left were missing. They
were not uncalled routines: the kit's functional blitter masks the
19-bit pointers (`& 0x7fffe`, i.e. 512 KB of chip RAM, like OCS)
and here the chip RAM is 2 MB. Shapes with a source above 512 KB (here
`$0a0350`, `$0c2a66`) were being read from `$020350` and `$042a66`.
`translate-engine.sh` replaces the mask with `MEMSZ - 2`.
`scripts/blit-test.c` repeats one of those blits on its own and compares it with
the `(A&B)|(~A&C)` model.

With argument `0` the routine does not terminate (it stays in a wait, to be
understood: probably a test of vertical blank or of a flag written by an
interrupt that does not run here). The driver answers `0` ("not handled") to every
read of an unmodeled custom register.

## SDL frontend

`sh scripts/build-sdl.sh` compiles `scripts/engine-sdl.c` (SDL2) against the translated
engine and opens a window with the dungeon view. Left and right arrows
turn the party (they write the direction, `a4 + 5956`) and call the
drawing routine again, `R` redraws, `Esc` quits. With `--screenshot F.bmp
--turn N` it draws one frame and saves the image without opening the window.

- Everything that touches the system goes through SDL: window, texture, keyboard,
  files. The translated engine knows nothing about macOS, so the same code
  compiles on Windows and Linux with `sdl2-config`.
- The screen conversion reads the 6 planes from the drawing buffer
  (table at `(1124,a5)`) and the palette from the `COLORxx` registers of the copper
  list at `$056ee4`; half-bright halves the 8-bit value, like PUAE.
- The four directions from the checkpoint give different, plausible views
  (corridor, walls, dark opening). They are not compared with PUAE: the only
  pixel-by-pixel reference remains the checkpoint frame.
- **It is not yet a game**: the main loop, the 50 Hz interrupts, the
  real game input and the audio are missing. The window calls the drawing
  routine by hand.

## Game loop

- Startup: `$057100` jumps to `$07f21a` (C startup), which calls `main` (`$06425c`) and then `$06450c`, `$071810` (prepares the dungeon screen) and `$0647d8`, the event dispatcher.
- Event queue: `$077024` enqueues (d0 = type, d1 = code; mouse position from `266,a5` and `268,a5`), `$076e06` dequeues. The queue is at `318,a5`, indices at `322`, `324`, counter at `326`. When it is empty the game waits at `$076e50`.
- Panel commands: table at `344,a5`, 10 bytes per box (x1, y1, x2, y2, code at +8, key mask at +9). The left click has mask `$20`.
- Interrupt: `$075a28` queues 11 tasks and runs them in a chain. The wait flag for buffer swaps is `1133,a5`.
- In the frontend (`engine-sdl.c`) the handler runs every 14,000 translated instructions, with INTENA at `$c020`, and the game step ends when `$076e50` is reached with the queue empty.
- Movement commands (`$064a3e`) wait for a game timer: if it is busy they are queued (`7868,a4`). A step must last a few tens of VBL frames (30 in the frontend) for the command to start.
- In the window the game advances in real time (one frame every 20 ms, never faster than real time); with `--press right,up,up` keys are tried at 1 s intervals even without a screen (`SDL_VIDEODRIVER=dummy`).
- The screen to show after a step is the visible buffer (`1128,a5`), not the drawing one.

## Audio

- VBL task `$075ff0`: states of the 4 channels at `$076080` (2 request, 1 start, 0 silence); tables at `$076084` and `$076094`; sample bank at `(40,a5)`. Sound requests: `$07dd64` and `$07ddee`.
- The frontend follows Paula's AUD registers and mixes at 44,100 Hz stereo (channels 0 and 3 on the left, 1 and 2 on the right). `--wav FILE` records, `--sound ID,VOL,CHANNEL` tries a sound.

## Translation size

- `translate-engine.sh` translates twice: the first time with all the entries, then `prune-roots.py` removes those that are case labels inside another function (and have no callers or pointers) and translates again. 427,549 lines become 310,726.
- The whole script takes about 15 seconds with `-O0`; `OPT=-O1` optimizes but takes about 8 minutes to compile.

## Library calls

- The `lib_mN` stubs call `amiga_call(m, N)` (frontend); `a6` says which library: exec `$9d5276`, dos `$9d9cc0`, intuition `$9d8d24`, graphics `$9d6e1e` (values from this checkpoint).
- Handled: dos Open/Close/Read/Write/Seek/Lock/UnLock/DupLock/CurrentDir/IoErr/Delay; exec AllocMem/FreeMem/OpenLibrary/OldOpenLibrary/CloseLibrary. The others print "not handled" and return 0.
- Files: reads from the saves then from the data (`--data`, `--saves`), writes to the saves. `--selftest` tests the layer.
- Exec messages: `PutMsg` -366, `GetMsg` -372, `ReplyMsg` -378, `WaitPort` -384, with the port lists in the game's memory. The messages to the parent's port (`rd32(A4+7764)`) are served by `server_message`: it logs the command (`BC_TRACE=1`), writes 6 to `msg+20` and sends the message back to the reply port (`msg+14`). Commands seen: 0, 1, 3, 8, 9, 10; 10 carries a word and a string (panel text, only logged).
- The level change opens `TempDungeons` (needed in the saves, `--saves`) and the level's data file (`bcdfc`).
- The routines that use files: level reading `f_06f952`, `f_074cc8`, `f_074e16`, `f_078f7e`; writes `f_07010e` and similar; level change `f_071678`.

## Dungeon map

- Cells: table at `$9e643c`, 4 bytes each, index `y*64+x`; the low 12 bits are the object number (0 = nothing).
- Objects: table at `$9e2d8c`, 20 bytes each; byte 5 type, byte 7 linked number (not necessarily a level), words at +8, +12, +14, +16.
- Party position and direction: `A4+5952` is the row (y), `A4+5954` the column (x), `A4+5956` the direction. Directions: 0 south (y+1), 1 east (x+1), 2 north (y-1), 3 west (x-1). Before a fix the tools had them swapped.
- Objects of a cell: linked list (word at +18, low 12 bits). Type at +5: 17 wall/door, 18 transporter (teleport or staircase), 20 variant. For type 18: word +10 = 0 if active, +12 and +14 arrival coordinates, +16 subtype (2 and 3 cause a level change if byte +7 is not zero, 4 only moves), byte +7 destination level.
- The level's staircase in the checkpoint: cell x=49, y=23 (object 225, destination level 2). Other transporters without a level: (5,18), (37,28).
- `engine-sdl --explore`, `--probe` and `--enter X,Y` test without a window; `--go X,Y` enters the cell and leaves the state for `--screenshot`.
- Level change verified from the staircase (49,23): arrival at x=27, y=20, cell table changed.

## Open points

- The ~100 C functions not reached statically: find the pointer
  tables.
- The 12 undecodable words reached by the flow: probably data
  after the jump tables in the assembly region.
- The other modules (`bcdfp` party creation, `bcdfu`) require the
  same analysis.
