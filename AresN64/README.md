# ares (Nintendo 64)

The Nintendo 64 support uses the Nintendo 64 core of [ares](https://github.com/ares-emulator/ares), by Near and the ares team. License:
ISC (`src/LICENSE`). The pictures are drawn by [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp), by Hans-Kristian Arntzen
(MIT license), which is a part of ares. Its other libraries (sljit, volk, xxHash, sse2neon) have their licenses next to or in their files.

- `src/`: copies of ares' files (commit `6925524f48444ff7bb637d6c4ce92a09e349de05`, 31 December 2026). Only the files that the
  Nintendo 64 needs are here.
- `patches/mesen.patch`: this project's changes to them, which are already in `src/`: calls to the memory viewer's and the debugger's
  code, the number of clocks since the start, what the save states need from the graphics card and the controllers (vibration), and
  three corrections (`docs/research/n64-verification-findings.md`).
- `Interface/`: this project's code around it.
  - `N64Core`: the only class that the rest of the emulator uses (`Core/N64` calls it).
  - `N64Engine`: what `N64Core` needs from ares: start, frames, controllers, memories, cheats, states.
  - `N64Debug`: frozen bytes, and the memory accesses and copies that the debugger wants to know.
  - `N64DebugRun.cpp`: runs the programs of both processors one instruction after the other while the debugger's windows need it, and its
    registers.
  - `N64Vulkan`: between ares and paraLLEl-RDP (takes the place of ares' `n64/vulkan/vulkan.cpp`).
  - `N64Rom`, `N64GameList.inc`: the cartridge's header, its security chip, and the list of games with their type of save (made from the
    list of ares' `mia`).
  - `N64Ares`: the base classes of ares' library.
  - `compat/`: small headers that take the place of ares' own ones for the picture, the sound, messages, files and its debugger.
- `AresN64.vcxproj`: built with the Clang compiler of Visual Studio ("C++ Clang tools for Windows"), like the other engines.

## No files of Nintendo

The console's own boot program (PIF) belongs to Nintendo: it isn't a part of this project, and nobody needs to look for it.
`N64Engine.cpp` (`boot`) does the same work: it starts the boot program of the cartridge with the values that the console gives to it.

## One console

Everything is global in this engine: there is only one console. MesenSP sometimes needs two (when the game changes, for the history
viewer...). `N64Core` hides this: the state of the consoles that aren't in use is kept in memory, and the engine changes from one to
the other when it is needed.

## Changes to `src/`

ares doesn't accept changes made with AI tools. Prefer changes in `Interface/`. When a change in `src/` is needed, mark it with
"MesenSP", then write the patch again with `python3 -I AresN64/vendor.py diff <folder of ares>`. `python3 -I AresN64/vendor.py check`
(part of `mise run test:n64`) checks that `src/` is ares' files plus this patch. Problems of this project aren't problems of ares or
paraLLEl-RDP: don't report them there.

## Update

1. `python3 -I AresN64/vendor.py copy <folder of ares>` (it applies the patch, too)
2. Change the commit in this file, and `StateVersion` in `Interface/N64Core.cpp` when the states of ares have changed (`SerializerVersion`).
3. Add new source files to `AresN64.vcxproj` (and to the `makefile`, when they aren't a part of another file).
4. `mise run test:n64`, and a build on Windows.

## What is used

- The recompilers of both processors (`sljit`), for computers with an x86-64 processor (SSE4.1) or an ARM64 processor. Their interpreters
  are only used while the debugger's windows are open.
- A graphics card with Vulkan 1.1 and a recent driver. Without it, games run, but most of them have no picture.
- Not used: the 64DD (disk drive), the Aleck 64 (arcade), the Transfer Pak, ares' own debugger.
