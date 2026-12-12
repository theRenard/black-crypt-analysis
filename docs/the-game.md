# The game: Black Crypt

> Technical terms are explained in the [glossary](glossary.md).

Black Crypt is a first-person dungeon crawler for the Amiga, released in 1992.
This page collects what is known about the game (with sources) and a map of
the files that make it up, as far as this project has analyzed them.

## The game

- **Who made it.** Raven Software developed it as its first game, and
  Electronic Arts published it. Work started in April 1990 with a budget of
  about $40,000. The credits list producer Christopher Erhardt, designer and
  writer Brian Raffel, programmers Ben Gokey and Rick Johnson, artists Brian and
  Steve Raffel, and composer Kevin Schilder (the CRPG Addict post spells the
  first name "Ken"). ([Wikipedia](https://en.wikipedia.org/wiki/Black_Crypt),
  [CRPG Addict](https://crpgaddict.blogspot.com/2018/12/game-313-black-crypt-1992.html))
- **Platforms.** Amiga only. A Mega Drive version was in development and never
  came out ([Wikipedia](https://en.wikipedia.org/wiki/Black_Crypt)); a complete
  PC port was never released either (see the RPG Codex article below).
- **Format.** Three 880 KB disks, plus a save disk for players who do not
  install it to a hard drive. The screen uses the Halfbrite mode, 32 colours
  chosen by the game plus 32 at half brightness (see [EHB](glossary.md#ehb)).
  ([Wikipedia](https://en.wikipedia.org/wiki/Black_Crypt))
- **Story.** The evil cleric Estoroth Paingiver was banished to a black crypt.
  Four champions of the guild must recover magic weapons from the crypt before
  he returns. ([Wikipedia](https://en.wikipedia.org/wiki/Black_Crypt),
  [CRPG Addict](https://crpgaddict.blogspot.com/2018/12/game-313-black-crypt-1992.html))
- **How it plays.** The player creates four heroes (fighter, cleric, magic user,
  druid) and explores the dungeon in real time, in 3D and from the first-person
  view, with the mouse and the on-screen panel. There are five spell levels with
  four spells each, spellbooks and scrolls, an automatic map spell, and one
  meter for food and water. Wikipedia describes the game as 28 levels and also
  mentions twelve interconnected dungeons, as quoted from a magazine. The two
  figures may count different things; this project has not checked.
  ([CRPG Addict](https://crpgaddict.blogspot.com/2018/12/game-313-black-crypt-1992.html),
  [Wikipedia](https://en.wikipedia.org/wiki/Black_Crypt))
- **Compared with its models.** Wikipedia calls it a real-time 3D game in the
  style of Dungeon Master. The CRPG Addict post says it draws mainly on Eye of
  the Beholder and adds ideas of its own.
- **Reception.** Wikipedia lists, among others, The One 92% (March 1992), Amiga
  Power 85% (March 1992), Amiga Joker 83% (April 1992), Play Time 83% (May 1992)
  and Power Play 72% (April 1992).
  ([Wikipedia](https://en.wikipedia.org/wiki/Black_Crypt))
- **Why a port is hard.** Rick Johnson, one of the original programmers,
  said in 2003 that the game logic was written in C and that Ben Gokey wrote
  about 28,000 lines of assembly for drawing, blitting and audio. He had the
  sources; this project has only the binary. The details are in the
  [first diary entry](diary/2026-12-12.md)
  ([RPG Codex, January 2003](https://rpgcodex.net/article.php?id=732)).

The MobyGames page for the game blocked automated access, so nothing here
comes from it. These facts come from two web pages read for this page
(Wikipedia and the CRPG Addict blog); the blog's reader comments were not
used.

## Where to play it today

On the Amiga with WHDLoad: the
[WHDLoad install page](https://www.whdload.de/games/BlackCrypt.html) documents
the installation used here, which needs Kickstart 1.3. This project also
[plays it in PUAE](../README.md) and is building a native
port (see the [project plan](project-plan.md)).

## The files of the game

The archive is a [WHDLoad](glossary.md#whdload) installation. Roles marked
"observed" were seen while running the game; the others are not analyzed yet.

| File | Size | What it is |
| --- | --- | --- |
| `BlackCrypt` | 13 KB | The main executable, a [Hunk](glossary.md#hunk) program. It is the [parent process](glossary.md#parent-process): it creates the port `BCMain`, loads the other modules with `LoadSeg` and serves them with messages (observed). |
| `bcdfq` | 87 KB | Executable of the intro and title (observed). It opens `bcdfr`. |
| `bcdfr` | 139 KB | Data read by the intro (observed). |
| `bcdfp` | 24 KB | Executable of the party creation, started as a separate process (observed). It reads the 63,010-byte resource `bcdfo`. |
| `bcdfo` | 63 KB | Resource read by the party creation (observed). |
| `bcdft` | 86 KB | The dungeon engine, stored compressed. Decompressed it is about 167 KB: compiled C (106 KB), text and tables, and hand-written assembly (45 KB, 39 routines touching the chips). See [engine layout](engine-layout.md). |
| `bcdfc` | 69 KB | A dungeon level: the game opens it when the party takes the staircase to level 2 (observed). |
| `bcdfu` | 141 KB | A Hunk executable; its role is not known yet. |
| `bcdfa`, `bcdfb`, `bcdfd`–`bcdfn`, `bcdfs`, `bcdfv`–`bcdfz` | 0.4–198 KB | Other data files of the game, not analyzed yet. |
| `BlackCrypt.Slave`, `BlackCrypt.info` | 6 KB, 7 KB | The WHDLoad slave (the loader and patches) and the icon that names it. |
| `configuration.dat` | 8 bytes | A tiny configuration file. |

The saves the game writes (`CHARACTERSA`, `OrigDungeonsA`, `TempDungeons`) are
described in the [engine layout](engine-layout.md#library-calls). The port keeps
them in plain files and reads the game data from the folder given with
`--data`.

## The code

The engine has three parts, laid out in the decompressed image of `bcdft`:
compiled C with the game logic, a block of strings and tables, and
hand-written assembly for the hardware (drawing with the
[blitter](glossary.md#blitter), the screen, input, [Paula](glossary.md#paula)
audio, the 50 Hz interrupt). The drawing routines are described in
[drawing routines](drawing-routines.md), the startup and the processes in
[Amiga research](amiga-research.md), and the dungeon map, events and audio in
the [engine layout](engine-layout.md).
