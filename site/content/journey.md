---
title: The journey
description: Where we want to get to and how.
---

Technical terms are explained in the [glossary](../notes/glossary/).

## Where we want to get to

A native, universal port (via [SDL](../notes/glossary/#sdl): macOS, Windows, Linux…), playable from the title to the ending, with [Apple Silicon](../notes/glossary/#apple-silicon) as the first target. The complete game already runs on the Mac through the [emulator](../notes/glossary/#emulator) [PUAE](../notes/glossary/#puae): the native port is the challenge.

## The road

1. **Understand what we have.** Only the Amiga [binary](../notes/glossary/#binary) ([68000](../notes/glossary/#68000)), no source. We trace the startup, extract the engine, and compare every step against the emulator's memory.
2. **Translate instead of emulating.** The 68000 code becomes C automatically with the [Amiga RE Kit](../notes/glossary/#amiga-re-kit), as in the N64 [recompilation](../notes/glossary/#static-recompilation) projects.
3. **Replace only the hardware.** Of the engine's 167 KB, only 39 routines really touch the [chips](../notes/glossary/#chipset). The drawing can stay the original thanks to a [functional blitter](../notes/glossary/#functional-blitter); what has to be written is the screen conversion, the audio, the input and the tasks of each [frame](../notes/glossary/#frame).
4. **The first dungeon frame.** This is the decision point: if it arrives without serious hitches we carry on, otherwise the game remains playable in PUAE.

![The original game and the port](./notes/img/port-architecture.svg)

## Why we think it can be done

Rick Johnson, one of the original programmers, wrote in 2003 that he had ported the game to OpenGL: game logic in C, about 28,000 lines of [assembly](../notes/glossary/#assembly) for drawing, [blitter](../notes/glossary/#blitter) and audio, replaced by 8,500 lines of C. Our measurements on the binary confirm the structure.

| Measure | Value |
| --- | --- |
| C functions to translate | 198 |
| Hardware routines | 39 |
| Blitter routines mapped | 20 |
| C → assembly calls to study | 120 |
