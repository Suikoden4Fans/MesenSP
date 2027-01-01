# Arcade games (Capcom CPS1): what was checked, and what was found

The code is in `Core/Arcade`. The picture, the addresses and the differences of each game, the encryption (Kabuki), the OKI 6295 and the QSound chip are
ported from [MAME](https://github.com/mamedev/mame) (tag `mame0289`, BSD-3-Clause: `src/mame/capcom/cps1*.cpp`, `kabuki.cpp`,
`src/devices/sound/okim6295.cpp`, `qsoundhle.cpp`). `tools/arcade-games` makes the list of the games (files, chips, switches, buttons) from MAME's
source. The processors are the 68000 of the Mega Drive (`Core/MD/M68k`) and the Z80 of the Master System (`Core/Shared/Processors/Z80`), which have their own tests. The YM2151
is ymfm's. The rest (EEPROM, clock chip, files, controls, save states, debugger) is this project's own code.

There are no games in the tests, and no file of a game was used here: everything was checked with programs that were written for it, in files
with the names of the real ones. MAME ran the same files.

The owner of the project tried real games on Windows: Knights of the Round (USA 911127) and Warriors of Fate (USA 921031, with an encrypted sound program
and QSound) can be played, and their pictures are right.

## How it is checked

`mise run test:arcade`:

1. `tests/Arcade/gen.py` makes 217 games with the names of real ones: the programs `main.s` (68000) and `sound.asm` or `qsound.asm` (Z80), with
   random steps. For each kind of board (104 different ones): 16 pictures with random layers, sprites, lines, stars, priorities and colors, and all the registers,
   switches and protections. Then the sound of both kinds of boards (4 encrypted programs), the EEPROMs, and the interrupts for a line.
2. `arcade-check programs`: the pictures, the memory and the sound of each game must be the recorded ones (`tests/Arcade/expected.txt`), for many of them
   also with the debugger. They were recorded when the same programs gave the same results in MAME (see below).
3. `arcade-check features`: files (`.zip` with the name of MAME, with another name, versions that need the files of the main version, missing
   files), controls of 1 to 4 players, coins, dials, handle, vertical screens, switches, cheats, frozen bytes, the memory viewer, saved data, and the
   debugger of both processors (`tools/debugger-check/m68k-z80.h`): steps, call stack, interrupts at any place, breakpoints on each kind of
   access and with conditions, steps by line and frame, steps back, changed registers and programs, save states in the middle of a picture, trace logger,
   disassembly (also of an encrypted program), labels, search, Lua.
4. `savestate-roundtrip`: a state that is loaded in a new console gives the same results, also with the states of the rewind function.

## Comparison with MAME

MAME 0.289 was compiled with only the driver of these boards, and ran the same files (Lua scripts wrote its pictures, memory and sound).

| What | Result |
|---|---|
| Pictures: 227 game versions, 16 random scenes each | All the same, and the same number of pictures |
| Registers, switches, buttons and protections of 227 versions | The same, with the differences below |
| Controls: 1,260 inputs of 59 types of controls | The same as in MAME's list |
| EEPROM: 9 random scripts for both types | The same |
| Interrupts for a line (Ganbare! Marine Kun): 9 scripts, 13 scenes each | The same, except for one scene where two interrupts are a few cycles apart |
| Time of the Z80 | The same (6,801 interrupts and 64,047 loops of a test program) |
| YM2151 | The same waves and volume. Only the noise has another phase |
| OKI 6295 | The same. MAME's sample rate is a whole number: its sound is a little later after some seconds |
| QSound | 4,000,000 samples, 0 different from the emulation that it comes from ([Furnace](https://github.com/tildearrow/furnace)'s copy) |
| Encrypted programs (5 games) | They run in the same way. Only a flag at power on is different, and MAME loses some commands that come very fast |

Differences that were left like this:

- When a game's chip has no multiplication or no number, MAME still answers at the address of the register before the first one (its "-1"). Here it's
  `$FFFF`, like the other addresses without a register.
- Two versions (`3wondersb`, `pokonyan`) stop MAME when all their registers are read. Only their buttons and switches were compared.

6 versions of MAME's list aren't included, because they don't work in MAME either: `sf2stt`, `3wondersbi`, `sf2amf`, `varthb3`, `pmonster`, `cps1mult`.

## Findings

### A1. The EEPROM: bits after the value, and "write all" (fixed)

- **Problem:** a program that reads more than 16 bits of a value got zeros, MAME's chip gives ones. "Write all" replaced the values, but the chip (and MAME)
  only clears bits that aren't erased first.
- **Check:** the scripts of `eeprom`.

### A2. Stars of Forgotten Worlds and Strider, with the picture upside down (fixed)

- **Problem:** they were one pixel beside the position in MAME.
- **Check:** `pictures/forgottn`, `pictures/strider`.

### A3. The stars blink in the same pictures (not a bug)

- The first comparisons showed another phase. MAME's Lua function `screen:pixels()` returns the picture before the last one, because the screen has two of them.
  The comparison was corrected, not the game.

### A4. A copy of Pang! 3 without its EEPROM (fixed)

- **Problem:** the program of `pang3b4` still asks for the EEPROM. MAME answers 0, here it was `$FFFF`.

### A5. Normal positions of the switches (fixed)

- **Problem:** in MAME's source, a later definition of a switch can replace an earlier one, and some are only active when another switch has a
  value. The list was made without these rules: `ghoulsu` and `willow` had wrong normal positions.
- **Change:** `tools/arcade-games/extract.py` has the rules of MAME's `insert_field`.

### A6. The program stopped when a debugger window was opened (fixed)

- **Reproduction:** open the memory viewer: crash at the next interrupt (found by `arcade-check features`, and on Windows by the test of the application).
- **Cause:** these boards have no event viewer, and the debugger's common code for interrupts always adds an event.
- **Change:** `ArcadeDebugger::ProcessInterrupt` only uses the call stack and the steps.

### A7. The debugger of the 68000 (fixed)

- `arcade-check features` found several problems that the Mega Drive's debugger also had: see C23 to C26 in
  [md-verification-findings.md](md-verification-findings.md).

### A8. The window of the Z80's debugger didn't open (fixed)

- **Reproduction:** Debug → Z80 Debugger on Windows: an error message. The window's picture (`ArcadeZ80Debugger.png`) didn't exist, like in C19.
- **Check:** `mise run test:ui-assets` finds it. It wasn't run before the first version for Windows.

### A9. "Run one frame" stopped in the middle of an instruction or an interrupt (fixed)

- **Cause:** the end of the picture set the stop at once, and the next access to the memory was already the one of an interrupt. Now the steps wait for the next
  instruction. The checks look at this after each step. They also found a problem in the debugger of all the consoles: see A2 in
  [application-findings.md](application-findings.md).

### A10. The picture was too wide (changed)

- The screens of these machines are 4:3 (3:4 when they are vertical), but the picture has 384 x 224 pixels. The application shows the pixels of the
  other consoles without stretching them. For arcade games, the real shape is now the default: Settings → Arcade → Video.

### A11. Files of a version without the ones of the main version (changed)

- **Problem:** the message was only on the screen for 3 seconds, and was easy to miss.
- **Change:** a window says which file is needed.

## Not included

- Other boards: CPS2, CPS1 "Changer" games with another board, Neo Geo, etc. The list and the loader are ready for more boards (`ArcadeBoard`).
- The windows for tiles, sprites, colors, events and registers in the debugger.
- Steps backwards for the Z80: it runs while an instruction of the 68000 waits, and the board can't be saved at this time.
