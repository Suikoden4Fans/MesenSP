# Nintendo 64: what was checked, and what was found

The console (`Core/N64`) uses the Nintendo 64 core of ares with paraLLEl-RDP (`AresN64/`, with the small changes of
`patches/mesen.patch`). These checks are for everything around it (cartridges, controllers, saves, picture, save states, cheats, memory
viewer, frozen memory), for what the engine expects from the program that uses it, and a comparison with pictures of a real console.

## How it is checked

`mise run test:n64`:

1. The files in `AresN64/src` are ares', plus the patch (`AresN64/vendor.py check`).
2. Seventeen cartridges written for this (`tests/N64/src`): the processor (arithmetic, fractions, memory, cache, TLB, exceptions, timer), all the
   video modes (NTSC and PAL), the graphics chip (triangles with depth, textures), the RSP with its vectors and its copies, sound with two
   rates, controllers with their accessories, 5 types of saved data, every kind of write for the frozen memory, known values for the memory
   viewer, and the 3 orders of the bytes of cartridge files. They start with libdragon's boot program (public domain) and contain no code
   from Nintendo. Each one runs for 120 frames with input. The pictures, the memory and the sound must be the recorded ones, also with the
   memory viewer and with garbage in new memory. The recorded results are those of the recompilers: another mode of the engine has
   another sound (timing).
3. `n64-check features`: buttons, stick and vibration, keyboard, mouse, accessories (also plugged in later, and the automatic ones), Controller
   Paks and their files; pictures with all the resolutions; GameShark codes; bytes frozen in the RDRAM and in the RSP's memories, while the
   processor (each size, with and without its cache, through the TLB), the RSP, the cartridge, the controllers' chip and the graphics chip
   write to them; the memory viewer (values, addresses, changes that the program and the picture show); saved data of each type (new,
   saved, no file); files in `.zip`, with another extension, damaged; the region; without the Expansion Pak; save states of 10 programs in
   the same console, in a new one, after another resolution and after another console has used the engine; damaged states; the reset
   button; and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads and rewinds.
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

## Not bugs

- The first pictures of the free programs are black for about 50 frames: the boot program of a cartridge checks its first megabyte.
- A game without the "done" signal to the controllers' chip stops after 5 seconds: the real console does this, too.
- Frames per second of 59.83 (NTSC) and 49.92 (PAL): the console's real values.
- The colors of 16-bit pictures go up to 248, not 255: the video chip doesn't fill the lower bits.
