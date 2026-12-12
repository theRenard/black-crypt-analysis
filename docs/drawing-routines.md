# Engine drawing routines

> Technical terms are explained in the [glossary](glossary.md).

Step 1 of the plan: map the 20 engine routines that program the
blitter. Reproduce with `python3 scripts/blit-survey.py`. The addresses
refer to `inputs/bootstrap/relocated.bin` (base `$21000`), which has not
yet been verified against PUAE.

## The screen

- 320 pixels wide, 40 bytes per line, **6 bitplanes**. Every routine
  loops six times over the plane pointer table at `A5+1124`.
- The copper list sets `BPLCON0 = $6200`: 6 lowres planes without HAM,
  hence **Extra Half-Brite**, 64 colors (32 + 32 at half brightness).
- `A5` points to the engine's global variables block; `A6` holds
  `$DFF000`.
- Every blit waits for the blitter to finish (`BTST #6,DMACONR`) before the
  next one. Nothing relies on the blitter working in parallel with the CPU.

## Families

| Family | Routines | What they do |
| --- | --- | --- |
| Shape | `$45c6e`, `$45c76`, `$44d0c` | Generic masked drawing (minterm `$CA`, mask, shape, screen) with horizontal shift and clipping. Receives a descriptor in `A0`. `$45c6e` alone has 18 callers. |
| Fixed-size icons | `$41780`, `$4183a`, `$41914`, `$477b4` | 48×24 and 48×29 pixel images, probably objects and portraits. |
| Text | `$41082`, `$41110`, `$41218` | Glyphs composed in a buffer, then drawn with one color per plane (minterm `$CA`/`$3A`). Two fonts: 5 and 8 pixels tall. `$41110` receives its arguments on the stack, so C calls it directly. |
| Fills and patterns | `$4239e`, `$42236`, `$422ec`, `$45ad6`, `$45ade`, `$45b2e` | Filled rectangles and dithering patterns (`$5555`/`$AAAA`, `$8888`/`$2222`). |
| Clears | `$440a0` | Clears areas 208 pixels wide (140 and 42 lines tall): probably the dungeon view. |
| Copies | `$4594a`, `$47482`, `$47538` | `A→D` block copies (minterm `$F0`), for example from a work buffer to the screen. |

## Shape descriptor (`A0` in `$45c6e`)

| Offset | Meaning (inferred) |
| --- | --- |
| `+0` | Offset in the globals table: pointer to the graphics bank |
| `+2`, `+6`, `+10` | Image, mask and plane size offsets in the bank |
| `+14` | Precomputed `BLTSIZE` |
| `+16` | Screen modulo |
| `+18`, `+20` | X and Y on screen |
| `+22` | Flags: bit 0 clipping path, bit 1 image/mask order reversed |
| `+26` | Height, for clipping |

## Consequence: the blitter can stay

The use of the blitter is simple: synchronous blits, standard minterms, no
line mode observed, no tricks with the CPU working in parallel. A software
**functional blitter** (executed instantly on
the write to `BLTSIZE`, with no cycle timing) is enough to run
these 20 routines as they are, automatically translated.

Amiga RE Kit already includes one (`run_blit` in `inputs/main/arek-host`),
along with a display decoder that supports EHB.

So the replacement work shrinks further:

1. **Blitter:** functional, already available. The drawing routines are
   translated without rewriting them.
2. **Display:** at every frame, read the 6 planes and the palette from the guest
   memory and convert them into an RGB image for macOS.
3. **The rest:** takeover and interrupts (emulated by calling the frame tasks at
   50 Hz), input and the 4 channels of Paula.

Rewriting the drawing in C becomes optional: it is only needed if in the future
we want to change how the game is rendered (higher resolution,
filters).

## Verification in the dungeon checkpoint

`python3 scripts/check-ehb.py SESSION_DIR` (same directory as the
[engine comparison](engine-layout.md#comparison-with-puae)) reads the
copper list from chip RAM and decodes the screen.

- The active copper list starts at `$056ee4` and writes `BPLCON0 = $6200`:
  6 planes, lowres, no HAM, i.e. EHB. Window `DIWSTRT=$2881`,
  `DIWSTOP=$f0c1`, `DDFSTRT=$38`, `DDFSTOP=$d0`: 320×200.
- The planes are at `$1c130`, `$1e070`, `$1ffb0`, `$21ef0`, `$23e30`,
  `$25d70`: `$1f40` apart = 8,000 bytes = 40 bytes × 200 lines.
- All 32 color registers are in the list (4-bit RGB).
- Decoding the 6 planes with the palette yields 99.20% of the pixels
  of the PUAE frame (63,491 out of 64,000). Note: PUAE halves the EHB colors on the
  8-bit value (`(c×17)>>1`), not on the 4-bit one.
- 509 pixels remain different, scattered between lines 70 and 195. Hypothesis, not
  verified: mid-frame palette changes made by the copper (the list has
  many `WAIT`s) and the mouse sprite.

## Open points

- The comparison with PUAE confirmed the EHB screen (see below). The 0.8% of
  differing pixels (509 out of 64,000) remains to be explained.
- Verify that at runtime no blit uses line mode (`BLTCON1` bit 0):
  in several routines `BLTCON1` is computed from the registers.
- Map the C callers of each family to give names to the game
  functions (view drawing, inventory, messages).
