# Nintendo 64: what was checked, and what was found

The console (`Core/N64`) uses the Nintendo 64 core of ares with paraLLEl-RDP (`AresN64/`, with the small changes of
`patches/mesen.patch`). These checks are for everything around it (cartridges, controllers, saves, picture, save states, cheats, memory
viewer, frozen memory, debugger), for what the engine expects from the program that uses it, and a comparison with pictures of a real console.

## How it is checked

`mise run test:n64`:

1. The files in `AresN64/src` are ares', plus the patch (`AresN64/vendor.py check`).
2. Eighteen cartridges written for this (`tests/N64/src`): the processor (arithmetic, fractions, memory, cache, TLB, exceptions, timer), all the
   video modes (NTSC and PAL), the graphics chip (triangles with depth, textures), the RSP with its vectors and its copies, sound with two
   rates, controllers with their accessories, 5 types of saved data, every kind of write for the frozen memory, known values for the memory
   viewer, functions, exceptions, interrupts, virtual memory and each load, store and jump of both processors for the debugger, and the 3
   orders of the bytes of cartridge files. They start with libdragon's boot program (public domain) and contain no code
   from Nintendo. Each one runs for 120 frames with input. The pictures, the memory and the sound must be the recorded ones, also with the
   memory viewer and with garbage in new memory. The recorded results are those of the recompilers. The debugger has its own recorded
   results: those of the engine's interpreters, whose time is a little different (N12).
3. `n64-check features`: buttons, stick and vibration, keyboard, mouse, accessories (also plugged in later, and the automatic ones), Controller
   Paks and their files; pictures with all the resolutions; GameShark codes; bytes frozen in the RDRAM and in the RSP's memories, while the
   processor (each size, with and without its cache, through the TLB), the RSP, the cartridge, the controllers' chip and the graphics chip
   write to them; the memory viewer (values, addresses, changes that the program and the picture show); saved data of each type (new,
   saved, no file); files in `.zip`, with another extension, damaged; the region; without the Expansion Pak; save states of 10 programs in
   the same console, in a new one, after another resolution and after another console has used the engine; damaged states; the reset
   button; and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads and rewinds.
   The debugger, with `debug.z64`: the place, the registers and the call stack after steps into, over and out of functions (`JAL`, `JALR`,
   branches with a call, recursion, a function in virtual memory), exceptions and interrupts, also between a call and its function;
   breakpoints with conditions on instructions and on reads and writes of each size, by the processor and by copies; frame and line steps, and
   steps back; registers, the next instruction and the program changed while it is stopped; save states; its window opened and closed;
   trace logger, disassembly, profiler, memory map, search, and a Lua script. The same for the RSP (without steps back), alone and
   together with the main processor. For each instruction of a frame, the registers and the addresses that the debugger shows must be the ones
   that the instruction uses.
4. `mise run test:ui-addresses`: the addresses that the application shows and the user types.

Everything but the change of the resolution also works without a graphics card with Vulkan: the game runs without the picture of the
graphics chip, and the application says why. (Checked by hand: `VK_ICD_FILENAMES` with a file that doesn't exist.)

There are no commercial games in the tests, and no file of the console itself.

## Comparison with a real console

The 408 programs of [Peter Lemon's N64 collection](https://github.com/PeterLemon/N64) come with a picture of what they show, most of them
from a real console. They were run here for 120 frames, with the recompilers and with the interpreters. They aren't in this repository
(they contain Nintendo's boot program).

| Programs | Result |
|---|---|
| Processor: instructions, fractions, exceptions, copies (126) | All the calculations are right. The registers of the coprocessor 0 have other values at the start (17 programs): theirs are those of a flash cartridge's menu. Different: the number of instructions in one frame (2), and the registers of the cartridge's interface after a copy (1) |
| RSP (69) | All right, except for 6 programs with instructions that don't exist officially |
| Graphics chip (129) | The same pictures, with the exceptions below |
| Video, sound, compression, other consoles (84) | The same pictures, with the exceptions below |

With Nintendo's boot program for the console, run here only for this comparison, the results of the same programs are the same.

Limits of the engine that these programs show (not changed):

- With one clock for each pixel, the "combined" color should be the one of the pixel before: it is 0 here (the `GRB` programs are black).
- Textures of 32 bits that were loaded as a palette (3 programs), and the colors of a picture with 8 bits for each pixel (1).
- A program that reads the address of a copy of the RSP while it is running only sees it at its start and at its end (the `YUV` videos).

## Findings

### N1. The recompilers were off

- **Problem:** ares only uses its recompilers when the option `Recompiler` is set. Nothing said so: everything worked, and all the checks
  passed, with the interpreters. Programs that calculate a lot ran at 18 frames per second instead of 118 on the computer of these tests.
- **Change:** `N64Engine::Load` sets the option. All the checks were run again.
- **Check:** the sound of the recorded results depends on it.

### N2. A copy of the RSP with several lines only copied one line for each recompiled block

- **Problem:** the RSP can copy several lines with one order. ares moved to the next line after each instruction, but with the recompiler, a
  whole block of instructions counts as one: the copy was much too slow. A program that starts the next copies after the normal time, without
  asking if the others are done, lost them (`RSPFastQuantizationMultiBlock16BIT`: only some of the columns of the picture).
- **Change:** `RSP::dmaStep` copies all the lines that belong to the time that has passed.
- **Check:** the program `rsp` starts 4 copies of 8 lines. Without the change, 2 of them are lost.

### N3. Textures that depend on the fraction of the mipmaps were invisible with one clock for each pixel

- **Problem:** paraLLEl-RDP only calculates this value (`LOD fraction`) with two clocks for each pixel. With one clock, its shaders used a variable
  without a value: 50 programs showed an empty screen.
- **Change:** it is calculated for both modes (`combiner_uses_lod_frac`).
- **Check:** the second rectangle of the program `graphics`. The 50 programs now show the same picture as the real console.

### N4. The next game couldn't read its EEPROM

- **Problem:** a write to the EEPROM needs 15 ms: the chip says that it is busy. When the game was changed, reset or turned off in this time, the
  event that ends the write was removed, but not the busy flag: the next game with an EEPROM could never save or load.
- **Change:** the flag is cleared when the console starts.
- **Check:** the programs with an EEPROM run one after the other.

### N5. The vibration stopped after half a second

- **Problem:** ares turns the motor off each time a state is made. The rewind function makes one every 30 frames.
- **Change:** the motor is a part of the state.
- **Check:** `save states: vibration`.

### N6. Each state threw the recompiled code away

- **Problem:** both recompilers of ares start again when a state is made, not only when one is loaded. With the rewind function, all the code of
  the game was recompiled 2 times in each second.
- **Change:** only when a state is loaded.
- **Check:** the games continue in exactly the same way after a state was made and after it was loaded (memory, pictures and sound of 10 programs).

### N7. The console's boot program

- **Problem:** the console starts with a program in the controllers' chip (PIF), which belongs to Nintendo. It can't be a part of this project, and users
  shouldn't have to look for it.
- **Change:** `N64Engine.cpp` (`boot`) does its work: it answers the security chip, sets the speed of the cartridge, copies the cartridge's own boot
  program and gives it its values.
- **Check:** compared with the real program (NTSC and PAL) at the moment when the cartridge's program starts: the registers of all the chips, the RSP's
  data memory, the controllers' memory, the TLB and the values that the cartridge's program uses are the same. What is different: temporary
  values of the real program, the number of clocks, and its code in the RSP's memory (only the 8 instructions that some cartridges need are
  there). After a reset, ares' version of the chip always says "power on"; this one says "reset", like a real console.

### N8. The engine only has one console

- **Problem:** all its state is in global variables, like in the engines of the Saturn and the PlayStation. MesenSP creates the new console before it
  deletes the old one, and the history viewer uses a second one.
- **Change:** `N64Core` keeps the state of the consoles that aren't in use, and changes from one to the other.
- **Check:** `2 consoles in turns`. The values that stay in the engine when another game is opened were searched with 60 changes between
  random programs, by comparing the complete states: only a counter of the video chip (its first frame was shorter), corrected in
  `VI::power`, and the flag of N4. The contents of the processor's empty cache lines also stay; nothing can read them.

### N9. A power cycle used memory that was already free

- **Problem:** `Emulator::InitConsole` copies the changes that were made in the cartridge (memory viewer) from the old console to the new one. The engine's
  copy of the cartridge was already freed then.
- **Change:** the engine uses the memory of `N64Core` directly, in the order of bytes that it needs, without a copy (up to 64 MB less).

### N10. The RSP's data memory has another order of bytes than all the others

- **Problem:** the engine keeps 32-bit words in the PC's order, except in this memory. The memory viewer showed it in groups of 4 mixed bytes.
- **Change:** `N64Engine::GetByteOrder`.
- **Check:** `memory viewer: all the memories`.

### N11. Messages for each call to the graphics library

- **Problem:** paraLLEl-RDP wants to know the threads that use it. A game is opened by one thread and runs in another: the library wrote an error message for
  each of its calls.
- **Change:** the thread is registered when it enters the engine.

### N12. The debugger runs the programs one instruction after the other

- **Problem:** a debugger must see each instruction, but ares' recompilers run whole blocks, and its interpreters give the other chips their time
  after each instruction. That is slow, and a little different from the recompilers: programs that wait for a chip see it a few instructions
  earlier or later.
- **Change:** while a window of the debugger needs the instructions, `N64DebugRun.cpp` runs them one by one with ares' interpreters, but in the
  blocks of the recompiler. Where the recompiler would start a block, it is asked for it (this makes its code, but doesn't run it). The other
  chips get their time, and interrupts are possible, only at the end of such a block. Normal play, the memory viewer and frozen bytes still use
  the recompilers.
- **Why the blocks matter:** the first version of this loop gave the other chips their time after every instruction that took long enough. One
  of the free programs of Peter Lemon (`CPUTest/CP1/TIMINGNTSC`, only used for this comparison) then never went on: the video chip got its time
  between two writes of the program, and after that it never was in the line that the program waits for. Found by running 408 of these
  programs with and without the debugger's windows. Now it comes to its end.
- **Check:** the recorded results contain one line with and one without the debugger for each program. The test program `debug.z64` has a call at
  the end of 4 KB: only there, a block ends between a jump and its next instruction, and an interrupt is possible there.
- **Limit:** opening the debugger's window can move an event of a game by a few instructions (N16). Steps, breakpoints and steps back always
  give the same result as long as it is open. A step back never starts at a state from before it was opened (the rewind function makes a new
  one then): the first version did, and went to another moment of the game. Found on Windows, where the window had just been opened (test
  "step back just after the window was opened").

### N13. What the tests of the debugger found

- **Looking changed the game:** one of the processor's registers is a random number. The engine takes it from the same generator as the small
  differences between memory chips that the boot program measures. Each time that the debugger's windows or the memory viewer read the
  registers, the generator moved on: the boot took a few clocks more or less, and everything after it came at another time. Found by the
  recorded programs, "with the memory viewer". **Fixed:** the debugger reads the number without using it up.
- **Saved in the middle of an instruction's display:** a state that was made when the debugger had already shown the next instruction showed it
  again after loading: the trace logger had it twice. **Fixed:** the state contains this. (States of the first test version still load.)
- After a breakpoint on a memory access, **step back** stayed at the same instruction: the clock was the one of the access instead of the
  start of its instruction. **Fixed.**
- **RSP:** the bytes that `SPV`, `SUV`, `SHV`, `SFV`, `LPV` and others read or write weren't the ones that the debugger named (breakpoints on
  memory). They now come from a list that follows the same rules as the engine, compared with the memory before and after each of them.
- **Lua:** `emu.memType` had no names for the last memories (`psxWorkRam`, and those of the Nintendo 64): the library that reads the names
  of the C++ values stopped at 160. Found by the PlayStation's script test, before any release had this problem. **Fixed**, and the
  compiler now checks it.
- **Registers for fractions:** when a game only uses 16 of them (bit FR of the status register is 0), the upper half of each one is the odd
  register after it. The engine keeps them together: the debugger showed odd registers that never changed. **Fixed.**
- **Registers of the window:** the number box didn't know values of 64 bits. It wrote a 0 into the register each time that it showed a new
  one. Found on Windows (the program counter was 0). **Fixed**, with a test for these views (`mise run test:ui-registers`).
- **Functions in virtual memory:** when a game calls a function whose page isn't in the processor's table, its handler has to add it first.
  The call stack showed such a function as `$7FFFFFFF`, and the profiler lost its place when it returned: it took the function before it
  from its list, too (this could also happen on other consoles, for functions outside of their memories). Found on Windows. **Fixed:** the
  address is filled in after the handler.

### N14. The disassembler

- **Main processor:** the text of 600,000 random instructions is the one of GNU's `objdump`, with the addresses of the jumps. Not the same on
  purpose: `objdump` names `SSNOP` and `EHB`, which this processor doesn't have (they do nothing).
- **RSP:** 200,000 random instructions, compared with ares' own disassembler: the same.
- The bytes of an instruction are shown as the number that they are for this processor (`3C1A8000`).

### N15. Speed with the debugger

`debug.z64`, a program that keeps both processors busy, on the computer of these tests (without a graphics card):

| | Frames per second |
|---|---|
| Normal | 88 |
| Memory viewer open | 87 |
| Debugger open | 25 |
| Debugger of the RSP open, too | 23 |
| Trace logger | 5 |

The engine only calls the debugger for instructions that a window needs (calls, returns, breakpoints, steps...), and shows it each of the
others once in a frame, like on the PlayStation. Most of the time is the one of the interpreters. A step back takes 0.15 seconds.

## Not bugs

- The first pictures of the free programs are black for about 50 frames: the boot program of a cartridge checks its first megabyte.
- A game without the "done" signal to the controllers' chip stops after 5 seconds: the real console does this, too.
- Frames per second of 59.83 (NTSC) and 49.92 (PAL): the console's real values.
- The colors of 16-bit pictures go up to 248, not 255: the video chip doesn't fill the lower bits.

### N16. The recompiler's clocks (not changed)

With the blocks of N12, three things are left that make the time with the debugger different from normal play. They come from ares' recompiler
(the same in its last published version, v148), which differs from its interpreter there:

- **Clocks that count twice:** it adds the clocks of some instructions together. When one of them needs more than the processor's caches (data that
  isn't in the cache, or a register of another chip), they are added for this, and again after it: up to 8 instructions.
- **Instruction cache:** it looks at the cache at the start of its code and of each line, but not when it enters this code in the middle.
- **Stores of 3, 5, 6 or 7 bytes** (`SWL`, `SWR`, `SDL`, `SDR`) use the cache once, and in the interpreter once for each part of 1, 2 or 4 bytes.

To be sure that nothing else is different, the first two were taken out of a copy for a test: the clock, the registers and the memory of
`graphics.z64` were then the same in each of 60 frames with and without the debugger, and so were 800,000 moments of the boot program where the
other chips get their time. The first differences in `processor.z64` and `debug.z64` were stores of the third kind.

The first one can be seen in the program of N12. It counts how often a loop with one calculation and one read from the video chip runs in a
frame, and contains the numbers of a real console:

| | Real console | Normal play | Debugger |
|---|---|---|---|
| `ADD.D` | 53175 | 49203 | 56492 |
| `ADD.S` | 53173 | 43580 | 56492 |
| `ABS.D` | 56095 | 56493 | 61013 |
| `CEIL.W.S` | 49985 | 43581 | 52598 |

Both additions take the same time on the console and with the debugger, but not in normal play: it depends on their place in the cache's line.
**Judgment call:** normal play keeps the time of ares, which its users have tested with many more games than this project can. The difference only is
this large in loops that do nothing but wait for a chip.

### N17. Resident Evil 2 stood still after some time

- **Report** (1 January 2027, with a video and the game): the picture stands still, and the music goes on. Once when the map opens, once in the
  middle of a fight.
- **Reproduction:** the same happened here in the first minutes, always with the same saved state and the same buttons. With four different random
  players, the game stopped after 137, 620, 1572 and 2195 frames.
- **Cause:** the program of the RSP sends the last commands to the graphics chip, and ends a little later. On the console, the graphics chip needs
  much longer to draw them, so the interrupt of the RSP always comes first. In ares, all the commands run at once. Most of the time, both
  interrupts came together. But the RSP only runs for a short time before the main processor continues, and if this time was over just between
  its last command and its end, the interrupt of the graphics chip came alone, 4818 clocks (26 microseconds) before the one of the RSP. The
  game doesn't send another picture after this. (What its program does with the two messages wasn't looked at.)
- **Change** (`RDP::syncFull` and `RDP::finish`, in `patches/mesen.patch`): the interrupt of the last command (`Sync_Full`) comes 85 microseconds later,
  and the graphics chip says that it is busy until then. mupen64plus-core uses the same time for all games (4000 steps of the counter at 46.875 MHz,
  `rsp_core.c`). **Judgment call:** it is a fixed time. The real one depends on the picture, and is longer, but this would also slow down the games.
- **Check:** the same four random players for 36,000 and 3 times 9,000 frames (fights, map, files, options): no stop. 408 free programs of Peter
  Lemon show the same pictures as before. `rsp.z64` contains a program of the RSP that does the same as the game's
  (`test_order`): the order was wrong 70 of 70 times before, and is right 70 of 70 times now, also with the debugger ("the RSP is done before the
  graphics chip" in `n64-check features`).
- ares has the same problem in its last version. (Not reported: it doesn't accept contributions made with AI tools.)
