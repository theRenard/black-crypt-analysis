# Drawing routines of the engine

Step 1 of the plan: map the 20 engine routines that program the blitter.
Reproduce with `python3 scripts/blit-survey.py`. Addresses refer to
`inputs/bootstrap/relocated.bin` (base `$21000`), still unverified against PUAE.

## The screen

- 320 pixels wide, 40 bytes per row, **6 bitplanes**. Every routine loops
  six times over the plane pointer table at `A5+1124`.
- The copper list sets `BPLCON0 = $6200`: 6 lowres planes without HAM,
  so **Extra Half-Brite**, 64 colors (32 + 32 at half brightness).
- `A5` points to the engine's globals block; `A6` holds `$DFF000`.
- Every blit waits for the blitter to finish (`BTST #6,DMACONR`) before
  the next one. Nothing relies on the blitter running in parallel with the CPU.

## Families

| Family | Routines | What they do |
| --- | --- | --- |
| Shapes | `$45c6e`, `$45c76`, `$44d0c` | Generic masked draw (minterm `$CA`, mask, shape, screen) with horizontal shift and clipping. Takes a descriptor in `A0`. `$45c6e` alone has 18 callers. |
| Fixed-size icons | `$41780`, `$4183a`, `$41914`, `$477b4` | 48×24 and 48×29 pixel images, probably items and portraits. |
| Text | `$41082`, `$41110`, `$41218` | Glyphs composed in a buffer, then drawn with one color per plane (minterms `$CA`/`$3A`). Two fonts: 5 and 8 pixels tall. `$41110` takes its arguments on the stack, so C calls it directly. |
| Fills and patterns | `$4239e`, `$42236`, `$422ec`, `$45ad6`, `$45ade`, `$45b2e` | Solid rectangles and dither patterns (`$5555`/`$AAAA`, `$8888`/`$2222`). |
| Clears | `$440a0` | Clear areas 208 pixels wide (140 and 42 lines tall): probably the dungeon view. |
| Copies | `$4594a`, `$47482`, `$47538` | Block copies `A→D` (minterm `$F0`), for example from a work buffer to the screen. |

## Shape descriptor (`A0` in `$45c6e`)

| Offset | Meaning (deduced) |
| --- | --- |
| `+0` | Offset into the globals table: graphics bank pointer |
| `+2`, `+6`, `+10` | Offsets of image, mask and plane size in the bank |
| `+14` | Precomputed `BLTSIZE` |
| `+16` | Screen modulo |
| `+18`, `+20` | X and Y on screen |
| `+22` | Flags: bit 0 clipped path, bit 1 swapped image/mask order |
| `+26` | Height, for clipping |

## Consequence: the blitter can stay

The blitter usage is plain: synchronous blits, standard minterms, no
line mode seen, no tricks with the CPU running in parallel. A
**functional blitter** in software (executed instantly when `BLTSIZE` is
written, without cycle timing) is enough to run these 20 routines
exactly as they are, translated automatically.

Amiga RE Kit already includes one (`run_blit` in `inputs/main/arek-host`),
together with a display decoder that supports EHB.

So the replacement work shrinks again:

1. **Blitter:** functional, already available. The drawing routines are
   translated without rewriting them.
2. **Display:** each frame, read the 6 planes and the palette from guest
   memory and convert them to an RGB image for macOS.
3. **The rest:** takeover and interrupts (emulated by calling the frame
   tasks at 50 Hz), input, and the 4 Paula channels.

Rewriting the drawing in C becomes optional: it only matters if we
later want to change how the game is rendered (higher resolution, filters).

## Open points

- Confirm against PUAE that the screen really is EHB: compare the palette
  and `BPLCON0` in the dungeon checkpoint.
- Check that no blit uses line mode (`BLTCON1` bit 0) at runtime:
  `BLTCON1` is computed from registers in several routines.
- Map the C callers of each family to name the game functions (draw
  view, inventory, messages).
