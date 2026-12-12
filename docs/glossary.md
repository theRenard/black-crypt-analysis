# Glossary

Short explanations of the technical terms used in the diary and in the notes.
Entries are grouped by topic. The images are explanatory diagrams,
not game graphics; they are regenerated with
`python3 scripts/make-glossary-images.py`.

## The Amiga and its hardware

### Amiga

A family of Commodore computers (1985–1996), very popular in Europe for
games. Black Crypt runs on the models with the original chipset, such as
the Amiga 500. Its strength was its chips dedicated to graphics and sound,
which work alongside the processor.

### 68000

The Amiga's processor, a Motorola 68000 running at about 7 MHz. The game
is written in instructions for this processor; an Apple Silicon Mac
instead uses [arm64](#arm64) instructions, so the code has to be
translated or emulated.

### Chipset

The Amiga's custom chips: **Agnus** (memory access, containing the
[blitter](#blitter) and the [copper](#copper)), **Denise** (produces the
image) and **Paula** (audio, disks, interrupts). The processor controls
them by writing to their [registers](#custom-registers).

### Custom registers

Special memory addresses, starting at `$DFF000`, that do not hold data but
control the chips: writing a value to a register starts an operation or
changes a setting. In Black Crypt's code, register `A6` almost always
points to `$DFF000`.

### Chip RAM

The part of memory that the custom chips can read and write on their own.
Screen, graphics and sounds must live there for the blitter, Denise and
Paula to see them.

### DMA

*Direct Memory Access*: a chip reads or writes memory on its own, without
the processor. On the Amiga almost everything goes through DMA: the screen,
the blitter, the audio.

### Blitter

The chip that copies and combines blocks of graphics memory much faster
than the processor. It takes up to three sources (A, B, C) and writes the
result to a destination (D). Black Crypt uses it to draw walls, objects,
monsters and text.

![The blitter combines mask, shape and background](./img/blitter-cookie-cut.svg)

### Minterm

The value that tells the [blitter](#blitter) how to combine sources A, B
and C, bit by bit. For example `$F0` copies A as it is, while `$CA` does
the masked drawing of the image above: where the mask is solid it takes
the shape, elsewhere it leaves the background. It is also called
*cookie-cut*.

### Mask

A two-color image (solid or empty) that indicates which pixels of a shape
are to be drawn. It is used to draw irregularly shaped objects over a
background without covering it with a rectangle.

### Copper

A small coprocessor that executes a list of instructions (the
*copper list*) synchronized with the screen's [beam](#raster). It can
change colors and settings at a given line. Black Crypt uses it to set up
the screen and the palette.

### Paula

The sound chip: 4 channels that play 8-bit digital samples directly from
[chip RAM](#chip-ram). Black Crypt uses it for sound effects. For each channel you write address, length in words, period (the smaller it is, the higher the pitch) and volume 0-64; at the end of the sample Paula reloads address and length from the registers.

### CIA

Two support chips (*Complex Interface Adapter*) that handle keyboard,
joystick, mouse buttons, ports and timers. The game reads the left mouse button and the keyboard from CIA-A; the keyboard arrives byte by byte on a serial port.

## The screen

### Raster

The image on a cathode-ray tube screen was drawn by an electron beam, line
by line, from top to bottom. The Amiga's chips are synchronized with this
beam.

### Frame

A complete image of the screen. In Europe (PAL) the screen is redrawn 50
times per second, so a frame lasts 1/50 of a second.

### Vertical blank

The brief moment when the beam returns from the last line to the first and
draws nothing (VBL for short). It is the right moment to update the screen
without flicker; the Amiga generates an [interrupt](#interrupt) at every
vertical blank.

![Frame and vertical blank](./img/frame-vbl.svg)

### Bitplane

The way the Amiga stores images. Instead of one byte per pixel, the image
is split into several "planes": each plane holds one bit per pixel, and
the bits of the same pixel taken from all the planes form the number of
its color. With *n* planes you get 2ⁿ colors. Black Crypt uses 6
bitplanes.

![How bitplanes form colors](./img/bitplane.svg)

### Palette

The table of the colors in use. The original Amiga has 32 color registers,
each with 4 bits for red, green and blue (4096 possible colors). The
number computed from the [bitplanes](#bitplane) selects a color in the
palette.

### EHB

*Extra Half-Brite*: a mode with 6 bitplanes. The first 5 select one of the
palette's 32 colors; the sixth, if set, shows the same color at half
brightness. This gives 64 colors with only 32 registers. It is the mode
Black Crypt uses.

![The Extra Half-Brite palette](./img/ehb.svg)

### Lowres

The Amiga's low resolution, 320 pixels per line, the one used by almost
all games.

### Sprite

Small images that the chips overlay on the screen on their own, without
touching the bitplanes, like the mouse pointer.

### Dithering

Alternating pixels of two colors in a dense pattern (for example a
checkerboard) to make an intermediate color or a veiled area appear. Some
Black Crypt routines fill rectangles with these patterns.

## The code

### Binary

The program in executable form, that is, the machine instructions the
processor reads. For Black Crypt we only have the binary, not the source
code written by the programmers.

### Assembly

The language closest to the machine: each line is a processor
instruction. Black Crypt's hardware layer is written by hand in 68000
assembly.

### Compiled C

Code written in the C language and turned into machine instructions by a
compiler. It can be recognized in the binary by repetitive patterns, such
as the [prologue](#prologue) `LINK` at the start of every function. Black
Crypt's game logic is compiled C.

### Prologue

The first instructions of a function, which set up space for its
variables. The C compilers of the time used the `LINK` instruction;
hand-written assembly code usually uses `MOVEM` to save the registers.

### Register

A small memory cell inside the processor. The 68000 has 8 for data
(`D0`–`D7`) and 8 for addresses (`A0`–`A7`). Assembly routines often
receive their arguments in registers.

### Routine

A piece of code with a specific task, called from other parts of the
program; in C it is called a *function*.

### Entry point

The address from which the execution of a program or a routine starts.

### Function pointer

A routine address stored in memory and called later, instead of being
written directly in the call instruction. Static analysis does not know
where it leads until the table that contains it is found: this is why
about 100 C functions remain to be linked.

### Jump table

A table of addresses used to jump to a routine chosen by a number, like a
C `switch`.

### Interrupt

A signal that interrupts the processor to immediately run a special
routine (the *handler*), for example at every [vertical
blank](#vertical-blank) or when a key is pressed. Then the program resumes
from where it was.

### Takeover

When a game turns off the operating system and takes direct control of the
chips, installing its own interrupt handlers. Black Crypt does it with
routine `$3eed0` and restores everything with `$3ef7a`.

### Hunk

The format of AmigaOS executable files: the program is divided into blocks
(*hunks*) of code, data or empty space, which the system loads into memory
and links together.

### Relocation

When a program is loaded at an address different from the intended one,
the addresses written inside it must be corrected. The AmigaOS loader does
this with the tables contained in the [hunks](#hunk). In the comparison with PUAE the engine is shifted by `$36100`.

### Decompressor

Code that expands compressed data. Black Crypt's engine (`bcdft`) is
stored compressed: a small decompressor expands it into memory before
running it.

### Overlay

A piece of program loaded from disk only when needed, to save memory.
Black Crypt loads the intro, the party creation and the dungeon engine
this way.

### Process

A running program managed by the operating system. Black Crypt starts the
party creation and the engine as separate processes, which talk to the
main program by exchanging messages.

## AmigaOS

### AmigaOS

The Amiga's operating system. It is made of **libraries** (exec, dos,
graphics, intuition…) that programs call to open files and windows and to
allocate memory.

### Kickstart

The Amiga ROM that contains the core of AmigaOS. Emulators need it to
start programs.

### Library

A collection of system functions. Programs open it and call its functions
at a fixed offset, for example `JSR -30(A6)`. Black Crypt's engine calls
29 different system functions.

### Exec, DOS, Intuition

The main AmigaOS libraries: **exec** handles memory, processes and
messages; **dos** files; **intuition** windows, screens and input.

### WHDLoad

A program that allows Amiga games made for floppy to be installed on a
hard disk. Our Black Crypt archive is a WHDLoad version: it contains the
game files and a small program (the *slave*) that adapts it.

### ADF

*Amiga Disk File*: the image of an Amiga floppy in a file.

## Tools and method

### Emulator

A program that imitates another computer, chip by chip, so the original
software runs on it unchanged. It works well but the game stays "closed":
it cannot be easily changed or improved.

### PUAE

The Amiga emulator we use, in the form of a *core* for RetroArch. It is
our reference: every result of the port is compared with what the original
game does in PUAE.

### RetroArch

An application that acts as a common container for many emulators
(*cores*), handling windows, controls and saves.

### Checkpoint

A complete emulator state saved to a file (also called a *save state*):
processor, memory, chips. It makes it possible to restart exactly from a
point in the game, for example inside the dungeon, and to read memory at
that moment.

### Trace

The recording of what happens during execution: which instructions, which
system calls, which values. It is used to understand the program's path
and to compare it with the port.

### Probe

A small test program that runs a part of the translated game and stops at
a precise point, to verify that everything up to there matches the
original.

### Reverse engineering

Reconstructing how a program works starting from the binary, without
having the source code.

### Disassembler

A tool that turns the binary's bytes into readable [assembly](#assembly)
instructions.

### Ghidra

A free reverse engineering tool from the NSA: it disassembles and tries to
reconstruct the code in a C-like form.

### Amiga RE Kit

A set of tools for reverse engineering Amiga games: it reads the
[hunks](#hunk), disassembles, translates 68000 code into C and compares
the results with the emulator. It is the basis of our work.

### Static analysis

Studying the binary without running it, following the instructions and
jumps. It is fast but does not see what is decided only at run time, such
as [function pointers](#function-pointer). The opposite is dynamic
analysis, with [traces](#trace) and an emulator.

### Static recompilation

Translating one machine's code into another's ahead of time, once and for
all, instead of interpreting it instruction by instruction while it runs
as an emulator does. It is the technique of projects like
[N64Recomp](#n64recomp) and the one we use: the 68000 becomes C, the C
becomes [arm64](#arm64).

### Runtime

The support code that the translated game expects to find: the simulated
Amiga memory, the system functions in use, the software blitter, the
screen conversion, the audio.

### Functional blitter

A software version of the [blitter](#blitter) that executes each
operation instantly, without reproducing the real chip's timing. It is
enough for Black Crypt because the game always waits for the end of each
operation.

### Guest memory

The memory of the Amiga simulated inside the program running on the Mac.
*Guest* is the imitated machine, *host* the real one.

### N64Recomp

A project that recompiles Nintendo 64 games for PC and other platforms.
It made, for example, Zelda 64: Recompiled possible.

## The port

### Port

Adapting a program so that it runs on a platform different from the
original.

### Apple Silicon

Apple's M-series processors, used in Macs since 2020.

### arm64

The instruction set of Apple Silicon processors (and of many phones). It
is completely different from the 68000.

### Mach-O

The executable file format on macOS, the equivalent of
[hunks](#hunk) for AmigaOS.

### AppKit

Apple's library for windows, menus and drawing on screen in macOS
applications.

### Copper list

The program of the *copper*, the Amiga's graphics coprocessor: a list of
instructions "write this value to that register" and "wait for this screen
line". The game uses it to set the mode, the palette and the bitplane
pointers, and to change the palette in the middle of the frame.

### Frontier (of the translation)

A point where the translator does not know where the code goes, for
example a jump through a register. It must be resolved by hand or with a
rule before it can continue.

### Stub

A placeholder function in place of an operating system call. For now it
stops the program saying what is missing; later it is written for real.

### SDL

A free, cross-platform library for window, graphics, audio, keyboard,
mouse, gamepad and files. The same code runs on macOS, Windows, Linux,
Android and iOS: it replaces [AppKit](#appkit) and the other system APIs.

![The original game and the port](./img/port-architecture.svg)

### VBL
Vertical blank: the interval in which the screen's beam returns to the top. On the Amiga it fires 50 times per second (PAL) and generates a level 3 interrupt. The game uses it as a clock: the handler (`$075a28`) updates the counters, reads the input and changes the bitplane pointers.

### Input event
An 8-byte entry in the game's 128-slot queue: type (2 = left click on a box, 4 = right click, 1024 and 2048 = timed events, ...), command code and mouse position. `$077024` enqueues them, `$076e06` dequeues them.

### Volume (GAMEDISK1:)
On AmigaOS a name like `GAMEDISK1:bcdfa` indicates the disk (volume) and the file. The port discards the volume and looks for the file in the data folder, ignoring case; written files go in the saves folder.

### AllocMem
An exec call that reserves memory. In the port the memory comes from a free area of the checkpoint's chip RAM and is never returned.

### Parent process
The main program `BlackCrypt` (port `BCMain`), which on the Amiga launches the engine as a child process and serves it with messages: it loads the data, writes the panel text. In the port a native function that answers the messages replaces it.

### Message (exec)
A structure that one process sends to a port with `PutMsg` and another receives with `WaitPort` and `GetMsg`. The receiver returns it with `ReplyMsg` to the reply port indicated in the message.
