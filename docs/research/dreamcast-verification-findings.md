# Dreamcast: what was checked, and what was found

The console (`Core/Dreamcast`) uses the core of Flycast (`Flycast/`, commit `b515623`, with the small changes of
`patches/mesen.patch`). This project doesn't check the accuracy of Flycast itself: these checks are for everything around it
(discs, controllers, memory cards, picture, save states, cheats, memory viewer, frozen memory), and for what the engine expects from
the program that uses it.

## How it is checked

`mise run test:dreamcast`:

1. The files in `Flycast/src` are Flycast's, plus the patch (`Flycast/vendor.py check`).
2. Eight programs written for this (`tests/Dreamcast/src`): polygons with textures and the 3 kinds of transparency, a picture drawn by the
   processor, controllers with memory cards, clock and vibration, sound with a program for the sound processor, a disc, memory,
   virtual memory (it also checks its own results, see D13), and the speed of the processor (D15). One of them is on discs in 5 formats: a GD-ROM with 5 tracks (`.gdi`,
   `.m3u`, `.cue`, `.chd`) and a normal CD with 2 sessions (`.cdi`). The engine's own BIOS starts them: they contain no code from Sega.
   Each one runs for 90 frames with input. The memory and the sound must be the recorded ones: normally, with the memory viewer, with the
   debugger's windows, and one instruction at a time (10 frames). The graphics card draws the pictures, so that they can be a little
   different on another computer: the colors of 300 parts of the last picture must be the recorded ones, with a small margin.
3. `dreamcast-check features`: buttons, stick and triggers of 4 controllers, keyboard, analog axes of XInput and DirectInput gamepads,
   arcade stick, mouse, light gun (position of the beam, reload), vibration; memory cards (new card, saved data, files, other
   devices connected while the game runs), clock of the console and of the memory card; cheats with conditions; bytes frozen
   in 6 places while the program writes to them; the memory viewer (values, addresses, changes of the data, of the program itself and
   of a texture); the 5 disc formats with the frequencies of the disc's music, 13 damaged or foreign files; a game with 2 discs; save
   states of 8 programs in the same console, in a new one, and after another console has used the engine; damaged states; the states of the
   rewind function (D14); the faster processor and disc (D15); 8 video settings; and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads and rewinds.
4. The debugger (`debugger` and `addresses` of the same command), with a ninth program (`debug.elf`) that runs in its own thread: steps
   into, over and out of functions (also one that calls itself, exceptions and interrupts), breakpoints on instructions and on
   accesses of both processors (single values, pairs, store queues, registers), conditions, steps of lines and frames, changed
   registers, program counter and code, states saved and loaded in the middle of a frame, windows opened and closed, trace logger,
   disassembly, search, and a script. Then steps, breakpoints, addresses and states with the program that uses virtual memory.
   Another check runs the engine without this debugger, and compares the addresses that the
   debugger shows beside the instructions with the accesses and jumps that follow: all 84 types of instructions that use an address.
5. `mise run test:ui-addresses`: the addresses that the application shows and the user types (all consoles).
6. On Windows, before a new version: the programs run with DirectX 11 (on Microsoft's software driver, there is no graphics card
   there), and a script opens the application's windows on one of GitHub's machines, uses them, and takes pictures, which are then
   looked at.

There are no commercial games in the tests, and no BIOS: the console's own BIOS couldn't be tried during the development.

## Findings

### D1. A crash when the application closes: two classes with the same name

- **Reproduction:** any program that uses the engine and ends normally: `Segmentation fault` in `VideoRenderer::~VideoRenderer`.
- **Cause:** Flycast and MesenSP both have a class called `Emulator`. The linker keeps one `Emulator::~Emulator()` for both, without any
  message: the end of Flycast's object ran the code for MesenSP's. `CheatManager` had the same problem, and `Renderer`
  (with its table of virtual functions) would have had it on Windows only.
- **Fix:** the build options rename Flycast's classes (`Emulator=FlycastEmulator`...). There is no name in both sets of object files anymore
  (compared with `nm`).

### D2. The engine only has one console

- **Problem:** all its state is in global variables. MesenSP creates the new console before it deletes the old one when the
  game changes, and the history viewer uses a second console while the first one waits.
- **Solution:** `DreamcastCore` keeps the state and the memory cards of the consoles that aren't in use, and gives the engine to the
  one that needs it.
- **Test:** "save states: ... replaced console", and "second console" while the first one runs in its own thread.
- **With 2 games at the same time,** each frame needs the complete state of both: 7 FPS, seen with the history viewer on Windows. The
  main game now stops while the viewer is open (Saturn too), and the viewer has its normal speed.

### D3. The engine's protection of the memory would stop the application on Windows

- **Problem:** the engine protects the pages of its memory to see the writes to translated programs and textures. Its own handler of
  these errors ends the process when an error isn't for it. The application is a .NET program, which has other errors of this
  kind, and handles them itself.
- **Solution:** `DreamcastHost` has its own handler, which only takes the errors for the engine's memory, and leaves the others to the
  handlers that come after it.

### D4. After loading a state in a new console, the picture stayed black for programs that don't use the 3D chip

- **Reproduction:** `dreamcast-check features states`: `memory.elf` and the discs, "new console: picture".
- **Cause:** when a program draws the picture itself, the engine only shows it again after a write to it. A program that has drawn
  its picture before the state doesn't do this.
- **Fix:** the state says whether the last picture was drawn like this (`isDirectPicture`). If so, the picture is taken from the video memory
  after loading.

### D5. The sound wasn't the same for the second game of a process

- **Reproduction:** `dreamcast-check programs`: the discs' music, when another disc was played before.
- **Cause:** the position in the current sector of the music wasn't reset for a new game. Nobody can hear this, but movies and recorded
  tests need the same sound each time.
- **Fix:** `sgc_if.cpp` (in the patch).

### D6. The date of the console

- **Problem:** the engine reads the computer's clock when the console is turned on, and each time that a game reads the clock of a memory
  card. A movie would play differently on another day.
- **Fix:** MesenSP gives the time of the start (it is in the movies), and the time that has passed is counted with the console's clocks.

### D7. Frozen bytes

- The recompiled programs write directly to the memory: there is no place where each write could be stopped. The bytes that the user
  freezes are checked every 448 clocks of the processor (2.2 microseconds), and put back when the program has changed them. A program that
  writes a value and reads it back at once can still see its own value.

### D8. An empty `.cue` file stopped the application (all consoles)

- **Reproduction:** open an empty file called `empty.cue`: `Segmentation fault` in `CdReader::LoadCue` (the PC Engine's reader, also in
  the original MesenCE).
- **Fix:** files without tracks aren't opened.

### D9. On Windows, the application stopped as soon as a game started

- **Reproduction:** open any disc with the first Windows build of the complete application: access violation in the engine's
  `BlockManager` (`sh4Dynarec` is null), found with `cdb` on one of GitHub's machines. The engine alone worked there.
- **Cause:** some files of the engine only register an object when the program starts (the recompiler of the main processor is one of them).
  Nobody calls them by name, so that Microsoft's linker leaves them out of the application when they come from a library.
- **Fix:** `InteropDLL.vcxproj` links the complete library (`/WHOLEARCHIVE:Flycast.lib`).

### D10. The debugger: which instructions it sees

- **Problem:** the recompiler translates the SH-4's program. The debugger needs to stop before each instruction, but the engine's
  interpreter, which can do this, is about 100 times slower with the debugger's work.
- **Solution:** the recompiler calls a function when it has no translation for an address. `DreamcastDebug::RunBlock` takes its place. The
  instructions that a window needs are never translated: calls, returns and exceptions (call stack, steps over and out of
  functions), breakpoints, and instructions that access memory when there is a breakpoint for memory and the address is in a watched
  page. They run in the interpreter, one by one. The recompiler still runs all the others. Everything is interpreted only for
  single steps, the trace logger, scripts, and steps of lines and frames.
- **Calls and returns:** a game can have 100,000 of them in a frame. The debugger only gets their addresses (`ProcessJump`), which takes
  0.1 µs instead of 0.3 µs for an instruction. `Profiler` (all consoles) also searched the functions of the complete call stack in a table
  for each call: it now keeps pointers to them (416,000 random operations give the same results as before).
- **Result:** the test programs take 1.0 to 1.1 times as long with the debugger's windows, and about 150 times with the trace logger.
  `debug.elf`, which does almost nothing but call functions (420,000 calls and returns in a frame), takes 14 times as long.
- **Evidence:** the 6 programs give the same memory and pictures in the 4 ways. The only exception is a counter of the sound
  processor that never stops, because the interpreter and the recompiler don't check the time at the same moments.

### D11. What the tests of the debugger found

- An exception right after `RTE` left the frame of the first one in the call stack: the debugger was told about the return after the
  new exception. **Fixed** (test "exceptions and interrupts").
- After loading a state that was saved while the debugger was stopped, the first step did nothing: the debugger saw the same
  instruction twice. The state now says that the debugger already knows it. **Fixed** ("states loaded in the middle of an instruction").
- The same instructions took 1 clock more after loading a state: the engine's interpreter runs two instructions at once when it can, and
  the last one before the state isn't a part of it. The interpreter now forgets it when a state is saved, too. **Fixed** (same test).
- The engine's own BIOS was shown as 1 MB of code: the disassembly followed bytes that aren't instructions. It now stops there. **Fixed**.
- An address in a register (`$8C230000`) couldn't be used in a condition, a watch or a script: `[r4]` was always 0, because the debugger's
  own addresses don't have the 3 upper bits, which only select how the memory is used. **Fixed**, for the Saturn too (`$26000000`).

### D12. The disassembler

- The text of all the 65,536 instructions is the one of `objdump` (binutils, `-m sh4`). The instructions with floating point numbers have
  another meaning with two bits of FPSCR: their text was assembled again with `as` for the 4 combinations (15,160 instructions), and
  the result was the same instruction each time.
- The names of the registers are the ones of the engine's lists (compared by a script: 296 registers of the system, the graphics chip, the
  disc drive and the SH-4).

### D13. Virtual memory: the games made with Windows CE

These games don't use the real addresses: a table (the TLB of the SH-4) says where each page of 4 KB is. When a page isn't in the table,
the processor calls the game, which adds the page, and then the instruction runs again. The other programs of the tests don't do this.

- **New program** (`mmu.elf`): code and data in pages that aren't in the same order in the work RAM, for 2 processes, with its own function
  for the missing pages, and with tables like those of Windows CE, which the engine reads by itself. It calculates its results a second
  time with the real addresses: no differences.
- **The game stopped in the debugger** (steps, trace logger, scripts): when the page of the *next instruction* was missing, the game went on
  2 bytes too early after it had added the page. The debugger read the instruction before the engine did, and the engine's exception
  uses the program counter of a processor that has already read it. In the test program: an illegal instruction in the first frame.
  **Fixed**: the engine is now the first to find out that the page is missing.
- **Accesses to a wrong address:** before a page is added, the debugger can't know where a write goes. It showed the virtual address as a real
  one, which could stop the game at a breakpoint of another memory. **Fixed**: it only sees the access when the instruction runs again.
- **Save states:** the engine keeps more pages than the 64 of the real table, and its states only have those 64. After loading a state, the
  game had to add pages again (another number of clocks than the first time), and in a new console the virtual memory stayed off for the
  programs that aren't recognized as Windows CE. **Fixed**: this project's states also have these pages (`WriteState` in
  `DreamcastCore.cpp`). States of the previous version still work.
- The debugger shows the real addresses everywhere (disassembly, breakpoints, memory), and the registers have the virtual ones. In
  conditions and in the watch window, `[r8]` and `[$00120000]` use the table, too. When an instruction reads a constant of the program
  from the next page, the disassembly shows a wrong address for it.
- No game made with Windows CE was tried.

### D14. With rewind on, every game stopped for 65 ms, 2 times each second

- **Reproduction:** Settings → Preferences → Advanced → "Show debug information", with any program, on Windows (version 2.2.1.3): the longest
  time between 2 frames is 62 to 65 ms in each half second, and 3 to 14 ms without rewind. A frame has 16.7 ms: the game stops for
  4 pictures, then runs too fast to catch up, and the sound can stop. The speed that the window shows stays at 60 FPS. A user reported
  slow games.
- **Cause:** the rewind function keeps a state each 30 frames. A state of the Dreamcast has 26 MB, and it was copied at least 4 times, each
  time to new memory. Windows gives new memory in pages of 4 KB that it first fills with 0: this takes much longer than the copy.
- **Fix** (`RewindData`, `Serializer`, `DreamcastCore::SaveState`): the engine writes its state directly into memory that is used again
  for the next states, and everything else is done by another thread. A state now only contains the blocks of 1 KB that are not the same
  as in the last complete state (one out of 30).
- **Second cause:** the size of the lists of the 3D chip changes all the time, and they come before the video memory and the work RAM in
  the engine's states. All the bytes after them were at another place, so that 2 states had nothing in common. This project's states
  have the memories first (version 3). States of the previous versions still work.
- **After rewinding,** each new state decompressed the last complete one again until the next one (15 seconds). It's now kept.
- **Result:** on Windows, the longest time between 2 frames is 6 to 10 ms with rewind (62 to 65 before). One picture of the program with
  polygons still showed 33 ms, and another one 6 ms: there is no graphics card on that computer, and it draws them itself. On Linux, the
  emulation stops for 5 ms (22 to 25 before), the other thread needs 5 to 12 ms (40 before), and a state takes 0 to 0.3 MB
  (0.12 MB or more before).
- **Test:** `RewindCheck` (`tools/savestate-roundtrip/rewind.h`) compares each state with the one that isn't compressed, forwards,
  backwards and in another order, also after a part of them was removed. It runs for this console, and for all the programs of
  `test:savestate` (NES, Game Boy, SNES, Master System, PC Engine, WonderSwan, Mega Drive, Atari and DS).
- The same change is used by the Saturn and the DS.
- **Run ahead** (off by default) needs a state for each frame, and the engine translates the program again after it loads one: games ran at
  10 to 25 FPS with this option. It isn't used for this console anymore.
- **Automatic save states** (every 5 minutes) also stopped the game, for the time that it takes to compress 26 MB (0.1 to 0.5 s). Another
  thread does it now, for states of 2 MB or more, and the previous file stays until the new one is complete.

### D15. Games that are slow on the console: faster processor and disc

A port made by fans was slow while an event started, and its music stopped, although the emulator ran at full speed (59.8 FPS): the game
itself needs more time than the console has. Two options help (Settings → Dreamcast → Speed), both off by default:

- **Processor:** the engine runs the SH-4 for 448 cycles, then all the other chips for the same time. The option makes the first number
  bigger (560 for 125%, up to 1344 for 300%). Flycast has another way (`Sh4Clock`), which divides the time of each translated block and
  rounds it: the smallest blocks don't become faster, and everything must be translated again after a change. The timers of the
  SH-4 also count the cycles inside of the 448: they use the right part of the time (`DreamcastSpeed::GetTime`), and never go back.
- **Waiting loops** keep the speed of the console: games read the same address again and again until the next frame starts, or count to
  give a slow chip some time. A faster processor would only do this more often, and the PC would need 2 or 3 times as long for it
  (`sound.elf`, which does nothing but wait: 97 FPS at most with 100%, 54 with 200% and 38 with 300% on Windows). `IsWaitingLoop` finds the small
  loops that only read addresses that don't change, or only count, and counts more cycles for them. These programs now need
  the same time with each speed. The other loops need more: a program that always works takes 2.8 times as long with 300%.
- **Disc:** the engine's option for the real BIOS (`FastGDRomLoad`), which this project also uses for the built-in one.
- **Test** (`speed.elf`): with 125%, 150%, 200% and 300%, the processor does 1.25, 1.5, 2 and 3 times as much work in 8 ms, the timer counts
  the same time for each frame and never goes back, and the waiting loops run as often as before. With the fast disc, the program on the
  disc reads the same data 5 frames sooner or more. The Windows version gave the same numbers.
- The options are a part of the movies and of the rewind function's states, like those of the other consoles.

## Judgment calls

- **Addresses:** the same memory has several addresses. The debugger shows the ones that most games use (`$8C000000` for the work RAM,
  `$A05F8000` and others as `$805F8000`), and accepts all of them.
- **No step back:** the debugger would need a state every few frames, and a Dreamcast state has 27 MB.
- **Keyboard:** the same keys move the stick and the D-pad. Most games use one of them, or both for the same thing. Each one can have its
  own keys in the settings.
- **Cable:** composite by default, like in Flycast: some games don't start with a VGA cable.
- **BIOS:** the engine's own one by default, or the console's when `dc_boot.bin` is there.
- **Resolution:** the console's (640x480) by default, so that the picture is the same as on a Dreamcast.
- **Saved data:** one memory card for each game and controller (`<game>.A1.vmu`...), with the name of the first disc, in the same
  format as other emulators (128 KB).

## Not done

- The debugger's windows for tiles, sprites, palettes, events and registers, and step back.
- Light gun: after loading a state, the position can be one pixel away from the one of the first time (the engine always moves it
  a little, and this isn't a part of its states).
- Keyboard and microphone of the console, modem and network, arcade games (Naomi, Atomiswave).
- Linux arm64, macOS: not tested. The engine uses its interpreter there (slow), and macOS has no picture.
