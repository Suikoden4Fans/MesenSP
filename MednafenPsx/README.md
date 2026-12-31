# Mednafen (Sony PlayStation)

The PlayStation support uses the PlayStation module of [Mednafen](https://mednafen.github.io/), by the Mednafen team (Ryphecha). License:
GNU GPL v2 or later (`src/COPYING`), which allows its use in this project (GPL v3).

- `src/`: copies of Mednafen's files, version 1.32.1 (April 2024). `src/mednafen` is Mednafen's folder `src`. Only the files that the
  PlayStation needs are here.
- `patches/mesen.patch`: this project's changes to them, which are already in `src/`: calls to the memory viewer's and the debugger's
  code, the parts that only Mednafen's own application needs are left out, and the number of lines of the picture depends on the video
  mode that the game selects (Mednafen shows a message when it isn't the one of the console's region).
- `Interface/`: this project's code around it.
  - `PsxCore`: the only class that the rest of the emulator uses (`Core/PSX` calls it).
  - `PsxEngine.inc`: what `PsxCore` needs from the engine: start, frames, discs, programs (PS-X EXE), memory cards, cheats, states.
    `src/mednafen/psx/psx.cpp` includes it, because the console's variables can only be used from there.
  - `PsxDebug.inc`: memory viewer, frozen bytes, debugger, and states in the middle of a frame (a part of `psx.cpp`, too).
  - `PsxState`: the save states. Each variable is saved with its name, so that the states still work after an update of the engine.
  - `PsxDisc`: the discs, for Mednafen's code. The files are read by Beetle Saturn's code (`BeetleSaturn/Interface/DiscImage.h`), which
    knows more formats (`.chd`).
  - `compat/`: small headers that take the place of Mednafen's own ones for messages, files and text.
- `OpenBios/`: the free BIOS that is used when there is no file with the console's own one. It is a part of
  [PCSX-Redux](https://github.com/grumpycoders/pcsx-redux) (MIT license, `OpenBios/LICENSE.txt`), in the version of
  [Beetle PSX](https://github.com/libretro/beetle-psx-libretro) (commit `b4ec581b`, folder `deps/openbios`: compressed, with 2 small
  corrections. `drain_dma.s` is the source of one of them).
- `MednafenPsx.vcxproj`: built with the Clang compiler of Visual Studio ("C++ Clang tools for Windows"), like the other engines.

## One console

Everything is global in this engine: there is only one console. MesenSP sometimes needs two (when the game changes, for the history
viewer...). `PsxCore` hides this: the state of the consoles that aren't in use is kept in memory, and the engine changes from one to
the other when it is needed.

## Changes to `src/`

Prefer changes in `Interface/`. When a change in `src/` is needed, mark it with "MesenSP", then write the patch again with
`python3 -I MednafenPsx/vendor.py diff <folder of Mednafen>`. `python3 -I MednafenPsx/vendor.py check` (part of `mise run test:psx`)
checks that `src/` is Mednafen's files plus this patch. Problems of this project aren't problems of Mednafen: don't report them there.

## Update

1. `python3 -I MednafenPsx/vendor.py copy <folder of Mednafen>` (it applies the patch, too)
2. Change the version in this file, and the version of the states in `Interface/PsxEngine.inc` when `MEDNAFEN_VERSION_NUMERIC` has changed.
3. Add new source files to `MednafenPsx.vcxproj` (the `makefile` finds them by itself).
4. `mise run test:psx`, and a build on Windows.

## What is used

- Everything runs in one thread. The processor is interpreted, which is fast enough (more than 5 times the speed of the console on a
  computer from 2020).
- Not used: the cable between two consoles, multitaps, the recorded sound files (`.psf`), Mednafen's own debugger.
