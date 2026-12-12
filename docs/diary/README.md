# Black Crypt port diary

One entry for each stage of the work. Each entry explains what we did,
why, what we discovered and where to resume. Stable technical details stay
in `docs/`; the diary tells the story of the path. Technical terms are
explained in the [glossary](../glossary.md).

File names only serve to keep the entries in order.

| Entry | Topic |
| --- | --- |
| [Does it make sense? Yes, but changing course](2026-12-12.md) | Rethinking the project, engine analysis, new plan, map of the drawing routines |
| [The engine in PUAE and the EHB screen](2026-12-12-b.md) | Comparison of the engine with PUAE's memory, confirmation of the EHB screen |
| [The engine becomes C](2026-12-12-c.md) | Translating the engine with the Amiga RE Kit, frontiers resolved in passes, first link |
| [The first dungeon frame](2026-12-12-d.md) | The translated engine draws the view: pixels identical to PUAE, except the objects on the floor |
| [The kit's blitter and 2 MB of memory](2026-12-12-e.md) | A mask error in the kit's blitter: after the fix the screen matches pixel for pixel |
| [The SDL window](2026-12-12-f.md) | An SDL2 frontend shows the engine's frame and turns the view with the arrow keys |
| [The game loop](2026-12-12-g.md) | 50 Hz interrupt, game input and event dispatcher in the SDL frontend; turning and moving forward work |
| [Files and saves](2026-12-12-h.md) | dos layer and the GAMEDISK1: volume on SDL, tested with a self-test; no real game path reached yet |
| [In search of a staircase](2026-12-12-i.md) | Automatic exploration and map probe: no path reaches the files, staircase not found |
| [Why 430,000 lines](2026-12-12-j.md) | Where the duplication in the translated C comes from and how it was reduced by 27% |
| [The audio](2026-12-12-k.md) | Paula's 4 channels with an SDL mixer; sounds checked in the registers and in duration, not listened to |
| [The staircase and the parent process](2026-12-12-l.md) | Staircase found (49,23); the level change requires the parent process via Exec messages; axes fixed |
| [The level change](2026-12-12-m.md) | A minimal native parent answers the engine's messages; the staircase loads level 2 and the map changes |
| [Everything in English](2026-12-12-n.md) | Docs, scripts, site and file names translated to English |
| [A page about the game](2026-12-12-o.md) | History with sources, links and a map of the archive files |
