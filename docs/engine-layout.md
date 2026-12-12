# Engine layout: C game logic and the assembly hardware layer

Static survey of the unpacked `bcdft` engine image
(`inputs/bootstrap/relocated.bin`, 166,676 bytes, base `$21000`).
Reproduce with `python3 scripts/engine-survey.py`. The image comes from
the synthetic bootstrap run and has not yet been compared with PUAE memory.

## Layout

| Range | Content |
| --- | --- |
| `$21000`–`$3b710` | Compiled C: 198 `LINK` prologues. 98 are reached by static flow; the rest are presumably called through function pointers. |
| `$3b710`–`$3eae4` | Strings and tables (90% printable): item names, messages. |
| `$3eae4`–`$49b14` | Hand-written assembly: register arguments, `MOVEM` prologues, `A6 = $DFF000`. |

This matches Rick Johnson's 2003 description: game logic in C, with
Ben Gokey's 68000 layer for drawing, blitting and sound.

## The hardware layer

- **Takeover:** `$3eed0` saves the OS state, disables interrupts and DMA,
  installs its own level 2 and 3 vectors and sets up the CIA. `$3ef7a`
  restores everything.
- **Frame interrupt:** `$3f928` runs 11 tasks every vertical blank,
  chained with `PEA`/`RTS`. They handle copper list updates, palette,
  input (CIA, mouse), timers and audio.
- **Audio:** `$3fef0` starts samples on the 4 Paula channels from a
  per-channel trigger table. It looks like sound effects, not a music player.
- **Blitter:** 294 register writes across about 25 routines. These draw
  walls, objects, sprites and text.
- **Input:** `$407dc` reads the fire button; `$404e2` and `$40008` handle
  keyboard and mouse.

## Interface figures

| Measure | Value |
| --- | --- |
| Assembly routines reached | 207 (6,298 instructions) |
| Assembly entry points called from C | 120 |
| Routines touching hardware directly | 39 (2,112 instructions) |
| Hardware accesses | blitter 294, DMA/interrupt 59, CIA 10, copper 5, audio 1 block |

## Consequence for the port

Only the 39 hardware routines need a macOS replacement. They split into
five families: blitter drawing, display (copper, palette, bitplanes),
audio triggers, input and interrupt/timing. Everything else, the C logic
and the assembly that only computes, can go through automatic translation.

The 120 C→assembly entry points are the boundary to trace in PUAE:
argument registers, buffers and effects on the screen.

## Open points

- The ~100 C functions not reached statically: find the pointer tables.
- The 12 undecodable words reached by flow: probably data after
  jump tables in the assembly region.
- The other modules (`bcdfp` party creation, `bcdfu`) need the same survey.
