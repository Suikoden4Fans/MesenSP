# PlayStation: what was checked, and what was found

The console (`Core/PSX`) uses the PlayStation core of Mednafen 1.32.1 (`MednafenPsx/`, with the small changes of
`patches/mesen.patch`). These checks are for everything around it (discs, controllers, memory cards, picture, save states, cheats,
memory viewer, frozen memory), for what the engine expects from the program that uses it, and a comparison of the engine with
recordings of a real console.

## How it is checked

`mise run test:psx`:

1. The files in `MednafenPsx/src` are Mednafen's, plus the patch (`MednafenPsx/vendor.py check`).
2. Eleven programs written for this (`tests/PSX/src`): polygons with textures and transparency, video modes (all the widths, 240, 256
   and 480 lines, 24-bit colors, NTSC and PAL), controllers, memory cards, a disc, sound, the processor with its geometry unit,
   memory, movie blocks, and functions, exceptions and interrupts for the debugger. One of them is on a disc too, with a track of data
   and one of music (`.cue`, `.ccd`, `.chd`). They start with the built-in BIOS (OpenBIOS) and contain no code from Sony. Each one runs for
   90 frames with input (the disc: 600). The pictures, the memory and the sound must be the recorded ones, also with the memory viewer,
   with the debugger (which sees each instruction and each access), and with garbage in new memory.
3. `psx-check features`: buttons, sticks and vibration of 2 controllers (digital, DualShock), keyboard, mouse, neGcon, GunCon and
   Justifier (position of the beam) in both ports; pictures of all the video modes with 3 settings; cheats of all types; bytes frozen in the
   work RAM, the scratchpad, the video RAM and the sound RAM, while the processor, the DMA and the graphics chip write to them; the
   memory viewer (values, addresses, changes that the program and the picture show); memory cards (new, saved, files of other sizes, no
   card, games with 2 discs); disc formats, damaged and foreign files; discs of other consoles; a BIOS of each region; a change of disc,
   with a disc that is missing; save states of 9 programs in the same console, in a new one, and after another console has used the
   engine; damaged states; and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads and rewinds.
   The debugger, with `debug.exe`: the place, the registers and the call stack after steps into, over and out of functions (`JAL`, `JALR`,
   `BLTZAL`, a function that calls itself, from the delay slot), exceptions, 3,000 interrupts at each place of a call; breakpoints for each
   size of access, also those of the DMA; conditions; steps of frames and lines; changed registers, program counter and program; states saved
   between two instructions; steps back, which must give all the registers and the position on the screen of the moment before; the trace
   logger; the disassembly and its search in the complete memory map; the profiler; Lua. For all the programs, the address that the
   debugger shows for each instruction must be the one that the processor uses then.
4. `mise run test:ui-addresses`: the addresses that the application shows and the user types.

There are no commercial games in the tests, and no BIOS from Sony.

## Comparison with a real console

The programs of [ps1-tests](https://github.com/JaCzekanski/ps1-tests) come with the text or the picture that a real console gave. They were
built here with a small replacement of the SDK that they need, and run with OpenBIOS. They aren't in this repository.

| Program | Result |
|---|---|
| `gte/test-all` | The same: 1150 of 1150 |
| `gpu/clipping`, `quad`, `rectangles`, `texture-flip`, `texture-overflow`, `triangle`, `uv-interpolation`, `vram-to-vram-overlap` | The same picture |
| `gpu/mask-bit`, `dma/memory-transfer` | The same text |
| `gpu/lines` | 64 pixels are different |
| `gpu/clut-cache` | 1 line is different |
| `gpu/transparency` | Only the part of the video RAM that isn't used is different |
| `mdec` (movies) | 15-bit: at most 1 of 31, 24-bit: at most 3 of 255 |

Limits of the engine that these programs show (not changed, games don't depend on them): a program that runs in the scratchpad or in the
registers isn't stopped by an exception; some exceptions of `SWC0`, `SWC2` and `SWC3`; the DMA bits of the graphics chip's status
while it draws; transfers to the movie decoder with less than 32 words, and the timing of its status.

## Findings

### P1. The engine only has one console

- **Problem:** all its state is in global variables, like in the engines of the Saturn and the Dreamcast. MesenSP creates the new
  console before it deletes the old one, and the history viewer uses a second one.
- **Solution:** `PsxCore` keeps the state, the memory cards and the discs of the consoles that aren't in use.
- **Test:** "2 consoles in turns", "save states", "second console" while the first one runs in its own thread.

### P2. Programs for the other type of television had no picture

- **Problem:** Mednafen shows a message instead of the picture when a program selects PAL on an NTSC console, or the opposite. Fan
  translations and conversions do this.
- **Fix** (in the patch): the lines of the picture depend on the video mode that the program selects.
- **Test:** `modes.exe` uses both types.

### P3. Pictures with 480 lines

- **Problem:** the console draws the even and the odd lines in turns. Shown one after the other, the picture shakes.
- **Solution:** 3 settings: blend (the default: parts that don't move have all the lines, parts that move only use the new ones), weave,
  and one half at a time. **Judgment call:** a real television shows something between these.
- **Found by the test "save states: modes":** after a change of the width in this mode, lines of the old picture stayed for one frame. The lines
  of another width are now replaced. **Fixed.**

### P4. DualShock: L3 and R3 while the sticks are off

- **Reproduction:** the controller's sticks are off (the Analog key), hold L3.
- **Problem:** the engine sent the button to the game. The controller can't do this in digital mode: the bits of L3 and R3 are always 1
  (nocash's PSX specifications, "Controllers - Standard Digital/Analog Controllers").
- **Fix:** `PsxCore` doesn't give these buttons to the engine while the sticks are off.
- **Test:** "buttons: DualShock without sticks".

### P5. Several conditions in a row in cheats

- The GameShark's `D0`-`D4` and `E0`-`E3` codes use the next code only if something is true. When the next code is a condition too, both
  must be true (DuckStation does the same). The first version skipped only one code: with `D0`, `D0`, `80`, the last code was used when the
  first condition was wrong. **Fixed** (test "cheats").

### P6. After loading a state, the controller had the sticks of the moment before

- **Problem:** `PsxCore` asks the engine whether the sticks are on after each frame. After loading a state, the first frame used the
  answer from before. **Fixed:** `PsxEngine::LoadState` asks again (test "save states: input").

### P7. Memory cards had the same name for all the games

- **Reproduction:** open two games one after the other: both used `_1.mcr`.
- **Cause:** the name was only set for games with several discs. **Fixed** (test "memory cards: no files for the other games"). A game with
  several discs uses the name of its first disc.

### P8. Discs of other consoles

- A `.cue` file doesn't say which console it is for. The Saturn's code showed the messages for all the discs that weren't for the
  Dreamcast. The order is now Dreamcast, Saturn, PlayStation, then the consoles that MesenCE already had, and the message for a disc
  that no console knows comes at the end (test "other files", and the Saturn's test for damaged files).

### P9. The Saturn's messages after its console was deleted

- **Problem:** the PlayStation reads discs with the Saturn's code, which sends its messages to the last Saturn console, even after this one
  was deleted. A damaged disc after a Saturn game could have stopped the application. **Fixed:** `SaturnCore` takes back the address
  when it is deleted. Found by reading the code.

### P10. The built-in BIOS

- [OpenBIOS](https://github.com/grumpycoders/pcsx-redux) (MIT license) starts games without Sony's BIOS. Its authors have a list of games
  that work with it. **Judgment call:** it's used when no file with a BIOS is found, instead of a message. The user's own BIOS is
  better for some games: Settings → PlayStation.
- The intro of the BIOS is skipped by default. The place of the call is the same in all of Sony's versions; in OpenBIOS it is found by its
  shape, like in Beetle PSX.

### P11. Not a bug: the frozen memory's check showed errors

- "frozen memory: work RAM, written by the processor" was wrong for 3 bytes of 32: the test program itself never wrote these
  bytes (`swl` and `swr` with other addresses). The program now writes all of them first. The same for the DMA's block, which had no
  room for its last results.

### P12. Not a bug: "disc 2 in the drive" stopped

- The disc program waited for the answer to its command, and took the "end of the track" of the music for it. A real console would have
  done the same. The program now waits for the right type of answer.

### P13. The debugger: the end of an instruction

- The processor runs the instruction after a jump before it jumps, and a value from the memory goes into its register after the next
  instruction (delay slots). `PsxDebugger` completes calls and returns one instruction later, the registers show the value that is still on
  its way ("Loading"), and changing the program counter forgets a jump that isn't complete.
- An interrupt can come between a jump and its delay slot. The BIOS then runs the jump again: a call must not be twice in the call stack
  (test "interrupts between a call and its function").

### P14. What the tests of the debugger found

- **Step back** went one instruction too far: while the processor waits for a value from the memory, the next instructions take no time, and
  the debugger only knew the clock. It now also counts the instructions with the same clock, and the save states contain this number.
  **Fixed** (test "step back").
- The position in the line was sometimes 1 pixel different after loading a state: the engine keeps a fraction of a pixel. **Fixed** (same
  test).
- The number of the line changed before the position went back to 0: the engine counts a line from the end of the last one. **Fixed**
  (test "frame and line steps").
- **Step over** `BLTZAL` or `BGEZAL` (calls with a condition) ran until the next call when the condition was false. The test only looked at
  the place where the debugger stopped, which was right, one loop later. Found by reading the code again. **Fixed**, and the test
  now also looks at the counter of the loop (test "steps over calls").
- `SW` showed an address while the cache is isolated. The BIOS clears the cache of the instructions like this, and the memory isn't used.
  **Fixed** (test "addresses used by the instructions").
- The **profiler** showed times that were longer than the time that had passed: at an exception, the debugger got the clock of the start of the
  frame. Found in the profiler's window on Windows, the test only looked at the number of calls. **Fixed**, and the clocks of all the
  functions together must now be the clocks that have passed (test "profiler").
- The **trace logger** showed no addresses on the left side: they are above `$7FFFFFFF`, which is a negative number in the application. It
  now gets the debugger's own address. The Dreamcast had the same problem. Found on Windows. **Fixed** (test "trace logger", for both).
- After a memory breakpoint, **step back** went to the start of the frame: the clock didn't contain the time since then while the debugger was
  stopped by an access, only when it was stopped before an instruction. Found by reading the code. **Fixed** (test "step back").
- Not a bug: `debug.exe` stopped in its first version, because it used the coprocessor 2 without turning it on. The console does the same.
- Not a bug: in 8,000 interrupts, none ever came at the call inside a function. The timer and the loop of the first version of `debug.exe` were
  always in step there. With one instruction more in the loop, each place has its interrupts.
- Not a bug: the mouse wheel seemed not to work in the panel with the registers. The script of the test on Windows turned it in the wrong
  direction. The change that was made for this has been taken back: the old and the new version did the same.

### P15. The disassembler

- 400,000 random instructions give the same text as GNU `objdump`, except for the names of a few short forms (`LI`, `MOVE`, `B`). This was
  checked once, it isn't one of the automatic tests. `objdump` doesn't know the commands of the GTE: their numbers are the ones of
  Mednafen's table. Instructions that the processor doesn't have are shown as `.word`.

### P16. Speed with the debugger

- Every instruction called the debugger while one of its windows was open: 315,000 in a frame of `polygons.exe`, which ran at 26 frames per
  second on the machine of the tests (321 without the debugger).
- `Disassembler::BuildCache` (all consoles) looked for the instruction in its list, and for the one before, each time. It now returns at once
  when the instruction is already known: 41 frames per second.
- A game runs the same instructions again and again, and the debugger only needs some of them each time: calls, returns, exceptions,
  breakpoints, and all of them during steps, with the trace logger and with scripts (`PsxInstructionNeeds`). The engine now shows it each of
  the others once in a frame, or again when it was written, and only counts them. The debugger adds the numbers to its counters at the end of the frame.
  Every 256 instructions at the latest, it's called anyway: it may want to stop. **118 frames per second.**
- **Test:** "instructions that it already knows" compares 25 frames of 10 programs with the trace logger, which sees everything: the same call
  stack after each frame, the same calls and clocks in the profiler, the same number of executions, reads and writes for each byte, and the
  same disassembly. "Breakpoints on memory accesses" adds breakpoints and starts steps while the debugger is stopped by an access.
