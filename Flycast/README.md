# Flycast (Sega Dreamcast)

The Dreamcast support uses the emulation core of [Flycast](https://github.com/flyinghead/flycast), by flyinghead, which comes from
reicast. License: GNU GPL v2 or later (`src/LICENSE`), which allows its use in this project (GPL v3). Its libraries have their licenses
in their files.

- `src/`: copies of Flycast's files (commit `b515623c6a88a10b76417891119cbe5c02faee23`, December 2026). Only the files that a Dreamcast
  needs are here: no arcade machines, no network, no menus.
- `patches/mesen.patch`: this project's changes to them, which are already in `src/`: the date of the console comes from this project
  (movies), two small things for the save states and for a new game in the same process, the place of the memories in the save states, the
  pages of the virtual memory (for the states and the debugger), the faster processor and disc, the virtual memory of the programs that
  aren't made with Windows CE, the interrupt at the end of a read of the disc, more memory for the recompiler, and the places where the
  engine calls the debugger.
- `Interface/`: this project's code around it.
  - `DreamcastCore`: the only class that the rest of the emulator uses (`Core/Dreamcast` calls it).
  - `DreamcastDebug`: the debugger's side of the engine. The recompiler doesn't translate the instructions that the debugger must see, and
    calls `RunBlock` for them: they run one by one in the engine's interpreter. All the others still run at full speed.
  - `DreamcastMmu`: virtual memory with the 64 entries of the processor's table, for the programs that aren't made with Windows CE (e.g. with
    KallistiOS). The engine's own functions keep every page that Windows CE has ever used.
  - `DreamcastSpeed`: the faster processor (Settings → Dreamcast → Speed).
  - `DreamcastHost`: what the engine asks its system for: files, saved data, messages, sound, date, and the memory protection.
  - `DreamcastVideo`: the graphics card. The engine draws in a picture that isn't on the screen, and this picture is copied back to the
    memory, so that it is used like the ones of the other consoles. Windows: DirectX 11. Linux (for the tests): OpenGL without a window.
  - `DreamcastStubs.cpp`: the engine's options, and empty functions for the parts of Flycast that aren't here.
  - `ChdReader.cpp`: `.chd` files, with the reader of libretro-common that is in `BeetleSaturn/`.
  - `BiosFont.inc`: the characters of the built-in BIOS (`vendor.py` writes this file, from Flycast's `fonts/biosfont.bin.zip`).
  - `compat/`: small headers that take the place of libraries that this project doesn't need (RetroArch, libchdr, zlib...), and of the
    engine's own debugger (`debug/gdb_server.h`).
- `Flycast.vcxproj`: built with the Clang compiler of Visual Studio ("C++ Clang tools for Windows"), like the other two engines.
  `InteropDLL.vcxproj` links all of it (`/WHOLEARCHIVE:Flycast.lib`): parts like the recompiler only register themselves when the program
  starts, and Microsoft's linker leaves out the files that nobody calls by name.

## Names

Flycast and MesenSP have different classes with the same names (`Emulator`, `CheatManager`, `Renderer`, `Serializer`...). The linker would
silently use the function of one of them for both. The build options rename those of Flycast (`Emulator=FlycastEmulator`...): add the new ones
there (`makefile` and `Flycast.vcxproj`) when an update brings others.

## One console

Everything is global in this engine: there is only one console. MesenSP sometimes needs two (when the game changes, for the history
viewer...). `DreamcastCore` hides this: the state of the consoles that aren't in use is kept in memory, and the engine changes from one
to the other when it is needed.

## Changes to `src/`

Prefer changes in `Interface/`. When a change in `src/` is needed, mark it with "MesenSP", then write the patch again with
`python3 -I Flycast/vendor.py diff <folder of Flycast>`. `python3 -I Flycast/vendor.py check` (part of `mise run test:dreamcast`) checks
that `src/` is Flycast's files plus this patch. Problems of this project aren't problems of Flycast: don't report them there.

## Update

1. `python3 -I Flycast/vendor.py copy <folder of Flycast, with its submodules>` (it applies the patch, too)
2. Change the commit in this file.
3. Add new source files to `Flycast.vcxproj` (the `makefile` finds them by itself).
4. `mise run test:dreamcast`, and a build on Windows.

## What is used

- The recompilers for x64 of the SH-4, of the sound processor and of the sound's DSP. The makefile uses the interpreters for other
  processors (much slower, not tested).
- One call of `DreamcastCore::RunFrame` runs exactly one frame of the console, in the thread that calls it (`ThreadedRendering` is off).
- Flycast's own BIOS (`reios`), or the console's if its file is there.
- Not used: arcade machines (Naomi, Atomiswave...), network, achievements, custom textures, the screen and the sound of Flycast.
