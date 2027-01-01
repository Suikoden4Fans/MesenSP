# Changelog

Changes in Super Mesen Plus (Suikoden4Fans/MesenSP on GitHub) since upstream MesenCE 2.2.1. Version 2.2.1-fork.1 is the release of
[bgyss/MesenCE](https://github.com/bgyss/MesenCE), which this project is based on. Each entry links to the
findings log that holds its evidence: the reproduction, the source for the intended behaviour, and
the test that keeps it fixed.

## 2.2.1.10

### Added

- **Arcade games: Capcom CPS1** ([findings](docs/research/arcade-verification-findings.md)), with parts of [MAME](https://github.com/mamedev/mame):
  - 227 versions of the games, as `.zip` files with the names and the files of MAME. A version that only has some of the files also needs the file of the
    main version in the same folder; a message says which one. No BIOS.
  - The sound of all the boards (YM2151 and OKI 6295, or QSound in stereo), the encrypted ones, and the copies with other chips.
  - Joysticks with up to 6 buttons for 4 players, the dials of Forgotten Worlds, the handle of Magical Pumpkin, coins, service button, and the switches
    with their names (Game → Game Settings).
  - The picture has the shape of the real screen (4:3), and vertical games are turned. The scores are saved for the games that did it.
  - Save states, rewind, movies, and cheats (address and value).
  - Memory viewer with freeze and unfreeze, and memory search.
  - Debugger for the 68000 and the Z80: breakpoints with conditions, steps (also backwards for the 68000), steps by line and frame, disassembly, names for
    the board's registers, call stack, trace logger, profiler, watch and Lua.
- Genesis, Sega CD, 32X: a new disassembler for the 68000, with the registers in the addresses, labels, and the addresses and values beside the instructions
  ([findings](docs/research/md-verification-findings.md), C25). The sound processor of the Saturn uses it, too.
- Genesis: "step back", and names for the registers of the picture, sound and input chips.

### Fixed

- Debugger of the Genesis and the Sega CD ([findings](docs/research/md-verification-findings.md), C23 to C26):
  - Breakpoints on instructions stopped one instruction too early, and also for instructions that were only read, but not run.
  - `BSR.W`, `BRA.W` and the conditional branches with a word were shown with a wrong size: "step over" and the call stack didn't work for them.
  - Steps by frame and line, and "run to interrupt", only ran one instruction.
  - Breakpoints on an odd address didn't stop for 16-bit values.
- Debugger, all consoles ([findings](docs/research/application-findings.md), A2): in rare cases, the game stopped by itself while a debugger window was
  open, or a window used the console's data while the game was running.

## 2.2.1.9

(Version 2.2.1.8 was only for tests.)

### Added

- **Nintendo 64** ([findings](docs/research/n64-verification-findings.md)), with the core of [ares](https://github.com/ares-emulator/ares) and
  [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp):
  - Cartridges as `.z64`, `.n64` and `.v64`, also in `.zip` and `.7z`. No BIOS and no plugins. A graphics card with Vulkan is needed.
  - Controllers with the analog stick and vibration, for 4 players, and the mouse. A Rumble Pak or a Controller Pak in each controller.
  - The memory of the cartridge (EEPROM, SRAM and flash: the type is known for the games that were sold) and Controller Paks (`.mpk` files).
  - The resolution of the console, or 2, 4 or 8 times more. With or without the Expansion Pak.
  - Save states, rewind, movies, and GameShark codes.
  - Memory viewer with freeze and unfreeze, and memory search, with the addresses of the console (`$80000000` for the work RAM).
  - Debugger for both processors (VR4300 and RSP): breakpoints with conditions, steps (also backwards for the main processor), disassembly,
    names for the console's registers, registers with 32 or 64 bits, vectors of the RSP, call stack, trace logger, profiler, watch and Lua.
    Games are slower while its window is open.

### Fixed

- Profiler: after the return from a function outside of the console's memories, the times went to the wrong function.
- Start after an update ([findings](docs/research/application-findings.md)): the application stopped with "missing dependencies" when another
  program used its library at this moment (for example OneDrive or a virus scanner). It waits for the file now, and a library of the previous
  version that is still open is replaced, too.

## 2.2.1.7

### Added

- **Sony PlayStation** ([findings](docs/research/psx-verification-findings.md)), with the core of [Mednafen](https://mednafen.github.io):
  - Discs as `.cue`, `.chd`, `.ccd`, and `.m3u` for the games that have several discs (Game → Change Disc), and programs (`.exe`).
  - No BIOS needed: OpenBIOS is built in. A BIOS of the user (`scph5501.bin`...) is better for some games: Settings → PlayStation.
  - DualShock with its sticks and vibration, digital controller, mouse, neGcon, GunCon and Justifier, for 2 players.
  - 2 memory cards (`.mcr` files, like in other emulators), save states, rewind, movies, and GameShark codes.
  - Memory viewer with freeze and unfreeze, and memory search, with the addresses of the console (`$80000000` for the work RAM).
  - Debugger: breakpoints with conditions, steps (also backwards), disassembly with the instructions for 3D calculations (GTE), names for the
    console's registers and the functions of the BIOS, registers, call stack, trace logger, profiler, watch and Lua. Games stay at full speed
    while its window is open (not with the trace logger).

### Fixed

- Sega Saturn: a disc that can't be read, opened after a game had been closed, could stop the program.
- Debugger of the Dreamcast, Saturn and Nintendo DS: "run to line" stopped at the end of the same line in some cases, when the game was already
  stopped on this line, instead of on the line of the next frame.
- Debugger of the Dreamcast: the bytes of an instruction are shown as one number (`2FE6`) in all the windows. The disassembly showed them in
  the order of the memory (`E6 2F`), and the trace logger's file as a number.
- Trace logger of the Dreamcast: the addresses of the instructions weren't shown on the left side, and the menu for an instruction didn't
  work.

### Faster

- Debugger, all consoles: an instruction that was already disassembled takes less time.

## 2.2.1.6

### Fixed

- Sega Dreamcast and Sega Saturn: the program closed when the memory viewer showed the memory of a processor instead of one of the
  console's memories, for example after "View in Memory Viewer" in the debugger. On the Saturn, this only happened at the addresses of the
  saved data and of the VDP1's picture ([D19](docs/research/dreamcast-verification-findings.md)).
- Sega Dreamcast: the menus of the debugger and of the trace logger, and "Add to Watch", use the console's addresses (`$8C31B2B6` instead of
  `$0C31B2B6`). The tooltip of an address also shows its 32-bit value.
- Memory viewer: the arrows for the next or previous read, write and execution don't search memories whose accesses aren't counted (all those of
  the Dreamcast) anymore. They could never find anything there.

## 2.2.1.5

### Fixed

- Sega Dreamcast: programs made with KallistiOS (games and ports made by fans) had wrong letters and pictures after some minutes, then a black
  screen for 30 seconds or more, 10 pictures per second, and holes in the music. The engine kept every page of the virtual memory that a
  program had ever used, and lost the new ones when its table was full. Programs that aren't made with Windows CE now use the processor's
  own 64 entries, like on the console ([D16](docs/research/dreamcast-verification-findings.md)). Version 2.2.1.4 said that such a game was
  slow by itself: this was wrong.
- Sega Dreamcast: the built-in BIOS tells the program when the disc drive has finished. KallistiOS waited up to one frame longer for each
  read ([D17](docs/research/dreamcast-verification-findings.md)).
- Sega Dreamcast: exceptions for addresses that aren't a multiple of the size, read-only pages, and the first write to a page, for the
  programs that use virtual memory.
- Sega Dreamcast: the debugger also shows the accesses of the store queues when a program uses virtual memory.

### Faster

- Sega Dreamcast: big programs were translated again each time that 10 MB were full, which stopped the game for more than a second. There
  are 64 MB now, and a part of a program is translated up to 20 times faster ([D18](docs/research/dreamcast-verification-findings.md)).

## 2.2.1.4

### Faster

- Sega Dreamcast: every game stopped for 65 ms (4 pictures) twice per second while rewind was on, which is the default. Now
  it's 6 to 10 ms, which is shorter than a picture. Saturn and Nintendo DS games had a shorter stop, which is shorter too
  ([D14](docs/research/dreamcast-verification-findings.md)).
- Rewind needs less memory for all consoles: its states only contain what has changed.
- The automatic save states of the Dreamcast, Saturn and Nintendo DS (every 5 minutes) don't stop the game anymore.
- Sega Dreamcast: run ahead (Settings → Emulation) isn't used, games ran at 10 to 25 FPS with it.
- History viewer: the game stops while the viewer is open with the Dreamcast and the Saturn. Both ran at 7 FPS before.

### New

- Sega Dreamcast: Settings → Dreamcast → Speed, for games that are also slow on the console, or that stop the music while they load (e.g.
  ports made by fans): a faster processor (up to 300%), and a disc that is read without waiting. The timers, the sound and the
  frames keep their speed ([D15](docs/research/dreamcast-verification-findings.md)).

## 2.2.1.3

### New name: Super Mesen Plus

- The program, its windows, messages and files have the name Super Mesen Plus instead of MesenCE. Help → About tells which program it is
  based on.
- The settings, saves and save states of the previous versions are still used: when there are settings in the folder `MesenCE` (or
  `Mesen2`) of the user's documents, it stays the program's folder. New installations use the folder `Super Mesen Plus`.
- The `.exe` in the zip file is `Super Mesen Plus.exe`. "Check for updates" of the versions 2.2.1.1 and 2.2.1.2 finds this version, and
  keeps the name that the user's `.exe` has.
- New icon, for the `.exe` and all the windows (`tools/make-icon`).
- Help → About names Shadow501, who makes this version.
- New address of the project: `github.com/Suikoden4Fans/MesenSP`. The previous one still works, and "Check for updates" uses it: it's the
  only one that the previous versions accept.
- File types that are opened by the program also work when there are spaces in the path of the `.exe`.

### New: Sega Dreamcast

- The core of Flycast (in `Flycast/`): discs as `.gdi`, `.cdi`, `.chd`, `.cue` and `.m3u`, and programs as `.elf`. No BIOS is needed for
  most games (`dc_boot.bin` is used when it is there). Controllers, arcade sticks, mice and light guns for 4 players, with the analog stick
  and triggers of the gamepads and the vibration, one memory card for each controller, games with several discs, save states, rewind,
  movies, cheats (decoded CodeBreaker codes), resolutions up to 3840x2880 and widescreen.
- Memory viewer with freeze and unfreeze, and memory search, with the addresses of the console (`$8C000000`...).
- The debugger for both processors (the SH-4, and the ARM7 of the sound): breakpoints with conditions, steps, disassembly with the names of
  the registers, floating point registers, call stack, trace logger, profiler, watch and Lua. The recompiler still runs the
  instructions that the debugger doesn't need, so that games stay fast while it is open. It also knows the virtual addresses that games
  made with Windows CE use. Step back isn't available, and the windows for tiles, sprites, palettes, events and registers don't know this
  console yet.
- Checked with programs written for it, on Linux and Windows:
  [dreamcast-verification-findings.md](docs/research/dreamcast-verification-findings.md).

### Fixed

- An empty `.cue` file, or one without tracks, doesn't stop the application anymore (all consoles with discs).
- Memory search: the window uses the same memory again at each refresh, instead of asking for new one (up to 700 MB less with a Dreamcast game).
- Debugger, all consoles: the profiler and the call stack take less time (all the functions of the call stack were searched in a table for
  each call).
- Debugger of the Saturn: watch, conditions, scripts and "Go to address" also accept the addresses without the cache (`$26000000`, the same
  memory as `$06000000`), which games often have in the registers.

## 2.2.1.2

### New: Sega Saturn

- The core of Beetle Saturn, from Mednafen (in `BeetleSaturn/`): discs as `.cue`, `.ccd`, `.chd` and `.m3u`, games with several discs
  (Game → Change Disc), control pad, mouse and light gun, saves in the console's memory and in a cartridge, extended RAM
  cartridges, Action Replay cheats, save states, rewind, movies, memory viewer with freeze and unfreeze for 8 memories, memory
  search. The BIOS of the console is needed (`sega_101.bin` or `mpr-17933.bin`).
- The debugger for the 3 processors (both SH-2 and the 68000 of the sound): breakpoints, steps, step back, disassembly with the names
  of the registers, call stack, trace logger, profiler, watch and Lua scripts.
- The memory viewer, the memory search and the debugger show the addresses of the console's memory map (`$06000000`...), like the
  other Saturn emulators.
- Checked with programs written for it, on Linux and Windows:
  [saturn-verification-findings.md](docs/research/saturn-verification-findings.md).

### New

- Memory search: right click on an address to freeze it, to unfreeze it, or to see it in the memory viewer.
- The BIOS of a console can be in a zip file, and the message for a file with a wrong size also shows the size of this file.
- Debugger of the 32X's SH-2 processors: the registers, and the addresses used by the instructions with their values.

### Fixed

- Mega Drive, Sega CD and 32X: 16 and 32-bit values have the correct byte order in the memory search, the memory viewer's search,
  tooltips, watches, conditions and Lua (`read16`, `read32`, `write16`, `write32`). Scripts that changed the order themselves must
  not do it anymore ([md-verification-findings.md](docs/research/md-verification-findings.md), C20).
- Mega Drive and Sega CD: "Go to" → "Reset" and the interrupts in the debugger (C21), and the stack shown for the Sega CD's 68000.
- Mega Drive and 32X: the debugger shows which code has run, the percentage of the ROM, and the list of functions (C22).
- Memory viewer: searching an integer of any size finds the values that have 8 or 16 bits, too.
- Debugger of the Mega Drive, the Sega CD and the 32X: what comes after the end of a function isn't shown as code before it runs, and
  the battery-backed RAM of the cartridges doesn't fill the disassembly with one block for each byte
  ([saturn-verification-findings.md](docs/research/saturn-verification-findings.md), S16, S17).
- Debugger of the DS: "Find occurrences" lists each instruction once.
- Debugger of all consoles: no more additional line at the end of a block of 64 KB (S15).

## 2.2.1.1 (2026-12-26)

The first release of this project. A short version of this list is in [RELEASE_NOTES.md](RELEASE_NOTES.md).

### New: Atari 2600

- A new console core: 6507 (cycle by cycle, 2.56M SingleStepTests), TIA and RIOT, for NTSC, PAL, SECAM
  and PAL60 games; 47 variants of bank switching, the DPC chip and the Supercharger; joystick, paddles,
  driving controller and keypad, selected for each game; the debugger, cheats, save states, rewind,
  movies, netplay and Lua. The TIA, the cartridge types and their detection are ported from Stella.
- Checked against Stella frame by frame (picture, RAM and every sound sample) on generated cartridges:
  [atari-verification-findings.md](docs/research/atari-verification-findings.md).

### New: Atari 7800

- 6502C, MARIA, TIA and POKEY (1 or 2 chips), NTSC and PAL; SuperGame, Activision, Absolute and bank set
  cartridges; 2-button joystick, light gun and the console's switches; the same tools as for the 2600.
- Checked against the circuit of the k7800 core (run with Verilator), access by access and pixel by pixel.

### New: Atari Lynx

- 65C02 (2.53M SingleStepTests), Suzy and Mikey (ported from Gearlynx), cartridges with save RAM or EEPROM, no boot
  ROM needed; rotated games; the same tools as for the 2600.
- Checked against Gearlynx after every instruction of 3,850 generated programs. The speed of the memory follows
  recordings of a real console.

### New: Nintendo DS

- The core of melonDS (exact copies of its files, in `MelonDS/`): both screens, touch screen with the mouse, sound, saves;
  Action Replay cheats, save states, rewind, movies, Lua, memory viewer with freeze and unfreeze, memory search. No BIOS needed.
- The debugger for both processors (ARM9 and ARM7): breakpoints, steps, step back, disassembly, call stack, trace logger,
  profiler and watch.
- Checked with programs written for it, on Linux and Windows. Four problems of the engine that games would have shown are
  avoided (white screens in the second game, states loaded just after the start, wrong first picture after loading, the ARM7's
  division function): [nds-verification-findings.md](docs/research/nds-verification-findings.md).

### New

- Zipped Mega Drive games open.
- "Save As Uncompressed" and "Load As Uncompressed" for save states.
- Freeze and unfreeze for the Mega Drive's Work RAM in the memory viewer.
- "Check for updates" looks for this project's releases. Before, it would have replaced the application by the next version of
  the original MesenCE, which doesn't have the additional consoles. The version number has 4 parts: the version of MesenCE,
  and the number of this project's release.
- Help → About names the projects whose code was added, and the zip of a release contains their licenses.

### Fixed

- Windows: the application no longer crashes at the start on a PC without a sound device.
- Mega Drive: the debugger windows of the Z80, of the Sega CD's 68000 and of the 32X's processors open (their pictures were
  missing), and the trace logger shows the registers of all these processors
  ([md-verification-findings.md](docs/research/md-verification-findings.md), C19).
- The help of the script window lists the processors and memories of all the consoles.
- Memory search: no error anymore when typing a 32-bit value ("Value was either too large or too small for an Int32"), and
  values above 2,147,483,647 work. With big memories (4 MB on the Nintendo DS), the window needs 1 GB less memory and doesn't
  slow down the application ([nds-verification-findings.md](docs/research/nds-verification-findings.md), N8).

## 2.2.1-fork.1 (2026-11-24)

The first release of this fork. Compared with upstream MesenCE 2.2.1 it adds three systems and
fixes emulation bugs found by differential tests, sanitizers and formal models.

### New: Mega Drive / Genesis

- A new console core: 68000 (ported from ares), Z80, VDP, YM2612 and PSG, for NTSC, PAL and
  Japanese consoles, with or without TMSS. Cartridges with battery RAM, serial EEPROM and the Sega
  mapper; 3- and 6-button pads, Team Player, Sega Mouse, Menacer and Justifier; Game Genie and Pro
  Action Replay cheats; the debugger, save states, rewind, movies, netplay and Lua.
- YM2612: Nuked-OPN2 (a cycle-accurate model of the chip die) is the default FM core; ymfm stays
  selectable as the faster option (Options → Mega Drive). Existing configurations keep the core they
  saved. ([findings C14, C15](docs/research/md-verification-findings.md))
- Sound balance: the PSG sits 2.8 dB lower against FM than in the first builds, matching Genesis
  Plus GX, PicoDrive and BlastEm (C16, C17). A DC blocker removes the YM2612's offset (C9).
- Accuracy fixes found by testing the whole library against Genesis Plus GX, PicoDrive and BlastEm
  (`mise run md-corpus`, [md-oracle-testing-strategy.md](docs/research/md-oracle-testing-strategy.md)):
  - The Z80's vertical-blank interrupt keeps its length (2,573 master clocks, measured in BlastEm)
    when a 68000 DMA stalls the bus (C13).
  - 68000 reads of the Z80 area without the Z80 bus return open bus, not `$FF` (Mega Games 3 in PAL,
    C10).
- Status: 1,119 of 1,130 cartridges in the local library agree with the reference emulators or
  differ for a reviewed reason (8, e.g. random attract modes); the 11 still flagged are listed in
  the findings.

### New: Sega CD / Mega-CD

- BIN/CUE discs with the Sega CD BIOS: sub CPU, program and word RAM, gate array, graphics chip, CD
  drive and controller, CD audio, RF5C164 PCM and backup RAM; Mode 1 cartridges (Flux) too. The sub
  CPU and its memory are in the debugger.
- All 31 discs tested reach their title screen, gameplay or FMV; 7 BIOS versions boot
  ([mcd-verification-findings.md](docs/research/mcd-verification-findings.md)).
- The PCM chip's level is halved to match the references (C12).
- Not yet supported: `.chd`, `.iso` + audio sets, the RAM cartridge, Sega CD 32X.

### New: 32X

- Both SH-2s (ported from ares, checked against 68,140 SingleStepTests), the 32X VDP and PWM sound.
  Runs with Sega's boot ROMs when present and MesenCE's replacement boot ROMs otherwise.
- 41 of 42 titles reach their title screen or gameplay with Sega's BIOS; Sega's Mars Check Program
  passes 159 of 161 tests ([32x-verification-findings.md](docs/research/32x-verification-findings.md)).
- Fixes since the 32X core was merged: SH-2 wait states and SDRAM burst timing from the
  Hardware Manual, the H32 picture, battery RAM through the bank window (36 Great Holes), PWM DC
  blocker and bus contention (C7-C9).

### Fixes in the other systems

- **NES:** OAM DMA restarted when a duplicated DMC DMA landed inside it (TLA+ model + test ROM);
  out-of-bounds reads in the HD Pack Builder (UBSan).
- **Game Boy:** `EI; HALT` with an interrupt pending returned past the HALT.
- **SNES / SA-1:** an extra cycle on read-modify-write instructions in emulation mode; SA-1
  vector-fetch cycles and NMI polling; three interrupt bugs on the 65816 and Z80.
- **GBA:** Thumb `PUSH` with an empty register list.
- **PC Engine:** decimal `SBC` with invalid BCD operands.
- **SPC700, Z80:** fixes from their SingleStepTests suites.

Logs: [docs/research/](docs/research/) (`*-verification-findings.md`).

### Tools and testing

- CPU test harnesses against the SingleStepTests suites (NES, Game Boy, SNES, SA-1, SPC700, Z80,
  GBA, PC Engine, 68000, SH-2), interrupt scenario harnesses, TLA+ models, save-state round trips,
  and recorded `.mtp` tests in `tests/` (all run by `mise` tasks; see [CLAUDE.md](CLAUDE.md)).
- `mesen-headless`: a native runner with bus traces, per-chip audio and state logs
  ([docs/headless.md](docs/headless.md)).
- CI runs ASan + UBSan over the whole Mega Drive console, including the vendored FM cores.
- Nix dev shell and `mise` tasks for building and testing.
