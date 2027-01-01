<p align="center"><img src="docs/images/icon.png" width="128" alt="Super Mesen Plus"></p>
<h1 align="center">Super Mesen Plus</h1>

**Super Mesen Plus**, by **Shadow501**, is an emulator of many consoles, for Windows. It's a modified version of
[MesenCE](https://github.com/nesdev-org/MesenCE), an emulator for the NES, SNES, Game Boy (GB/SGB/GBC), Game Boy Advance, PC Engine,
SMS/Game Gear and WonderSwan. Super Mesen Plus also plays the games of these consoles:

| Console | Files (also in `.zip` and `.7z`) | BIOS |
|---|---|---|
| **Arcade: Capcom CPS1** | `.zip` with the name of MAME (`sf2.zip`) | not needed |
| **Nintendo 64** | `.z64`, `.n64`, `.v64` | not needed |
| **Sony PlayStation** | `.cue`, `.chd`, `.ccd`, `.m3u`, `.exe` (not zipped) | not needed for most games |
| **Sega Dreamcast** | `.gdi`, `.cdi`, `.chd`, `.cue`, `.m3u` (not zipped) | not needed for most games |
| **Sega Saturn** | `.cue`, `.chd`, `.ccd`, `.m3u` (not zipped) | needed |
| **Nintendo DS** | `.nds` | not needed |
| **Atari 2600** | `.a26`, `.bin` | not needed |
| **Atari 7800** | `.a78`, `.bin` | not needed |
| **Atari Lynx** | `.lnx`, `.lyx` | not needed |
| **Sega Genesis / Mega Drive** | `.md`, `.gen`, `.bin`, `.smd` | not needed |
| **Sega 32X** | `.32x` | not needed |
| **Sega CD / Mega-CD** | `.cue` (not zipped) | needed |

Save states, rewind, movies, the memory viewer, memory search and the debugger work with all of them.

**[Download for Windows](https://github.com/Suikoden4Fans/MesenSP/releases/latest)** (Windows 10 or 11, 64-bit) ·
[What is new](RELEASE_NOTES.md) · [All the changes](CHANGELOG.md)

## Where it comes from

- **Shadow501** makes this version, which adds the Atari 2600, Atari 7800, Atari Lynx, Nintendo DS, Sega Saturn, Sega Dreamcast, Sony
  PlayStation, Nintendo 64 and the arcade games of Capcom's CPS1, with the projects below.
- **[Mesen](https://github.com/SourMesen/Mesen2)**, by Sour, and **[MesenCE](https://github.com/nesdev-org/MesenCE)** (Mesen Community
  Edition), by its contributors: the emulator, with its other consoles.
- **[bgyss/MesenCE](https://github.com/bgyss/MesenCE)**, by Brian Gyss: the Genesis, Sega CD and 32X, and many of the tests. It's an
  example of developing an emulator with the assistance of an AI (LLM), backed by automated differential testing, sanitizers and formal
  verification (TLA+). This version is based on it, and was developed in the same way.
- **[MAME](https://github.com/mamedev/mame)** (arcade games), **[ares](https://github.com/ares-emulator/ares)** with
  **[paraLLEl-RDP](https://github.com/Themaister/parallel-rdp)** (Nintendo 64),
  **[Mednafen](https://mednafen.github.io)** (Sony PlayStation and Sega Saturn), **[OpenBIOS](https://github.com/grumpycoders/pcsx-redux)**
  (the built-in BIOS of the PlayStation), **[Flycast](https://github.com/flyinghead/flycast)** (Sega Dreamcast),
  **[Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro)** (Sega Saturn),
  **[melonDS](https://github.com/melonDS-emu/melonDS)** (Nintendo DS), **[Stella](https://github.com/stella-emu/stella)** (Atari 2600),
  **[k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer)** (Atari 7800), **[Gearlynx](https://github.com/drhelius/Gearlynx)** (Atari
  Lynx), and the other projects in Help → About. The icon comes from the one of Mesen, by FrankenGraphics.

Please don't report problems of this version to these projects.

## Mega Drive / Genesis, Sega CD and 32X (this fork)

### Mega Drive / Genesis

Cartridge games (`.md`, `.gen`, `.bin`, `.smd`, also in `.zip`/`.7z`).

- **Emulation:** 68000 (derived from ares), Z80, VDP (all display modes, shadow/highlight,
  interlace, DMA and FIFO timing, mid-line palette/scroll/register changes), YM2612 (the
  cycle-accurate Nuked-OPN2 core by default, or the faster ymfm) and PSG; NTSC, PAL and Japanese
  consoles, with or without TMSS.
- **Cartridges:** battery RAM, serial EEPROM saves (35 known ROMs), the Sega bank-switching mapper
  (Super Street Fighter II).
- **Input:** 3- and 6-button pads, Sega Team Player (4 pads per port), Sega Mouse, Sega Menacer and
  Konami Justifier (aimed with the mouse).
- **Tools:** Game Genie and Pro Action Replay cheats, save states, rewind, movies, netplay, the
  debugger for the 68000 and Z80 (breakpoints, trace logger, code/data logger, memory, tile, tilemap,
  sprite, palette and register viewers, event viewer), Lua scripting, and a headless runner with a
  bus trace (`docs/headless.md`).
- **Settings:** Settings → Mega Drive (region, console model, FM core, volumes, controllers, key
  bindings, video).

### Sega CD / Mega-CD

Disc images as BIN/CUE (open the `.cue`), with the Sega CD BIOS for the disc's region in the
`Firmware` folder (`[BIOS] Sega CD (USA).bin`, `[BIOS] Mega-CD (Europe).bin`,
`[BIOS] Mega-CD (Japan).bin`; the program asks for a missing one).

- **Emulation:** the sub 68000 at 12.5 MHz, program and word RAM (1M and 2M modes), the gate array,
  the graphics (scaling/rotation) chip, the CD drive and controller, CD audio with the fader, the
  RF5C164 PCM chip and backup RAM. Mode 1 (a cartridge using the CD unit, e.g. Flux) works too.
- **Tools:** save states, rewind, movies, the sub CPU in the debugger (memory types for program,
  word, backup, PCM and CD controller RAM).
- **Not yet:** `.chd`, `.iso` + audio sets and compressed audio; the RAM cartridge.

### 32X

Cartridges as `.32x`. The 32X runs with Sega's boot ROMs when they are in the `Firmware` folder
(`32X_M_BIOS.bin`, `32X_S_BIOS.bin`, `32X_G_BIOS.bin`), and with its own replacement boot
ROMs otherwise.

- **Emulation:** both SH-2s (ported from ares; cache and on-chip DMA, divider, timer and serial
  modules), the 32X VDP (packed, direct-colour and run-length modes) and PWM sound.
- **Tools:** save states, rewind, movies, both SH-2s in the debugger.
- **Not yet:** Sega CD 32X (CD 32X games); the heaviest titles run at about real time.

### How it was built and checked

- Plans: [mega-drive-genesis-feasibility.md](docs/research/mega-drive-genesis-feasibility.md),
  [sega-cd-feasibility.md](docs/research/sega-cd-feasibility.md),
  [32x-feasibility.md](docs/research/32x-feasibility.md).
- Every test and fix, with sources: [md-verification-findings.md](docs/research/md-verification-findings.md),
  [mcd-verification-findings.md](docs/research/mcd-verification-findings.md),
  [32x-verification-findings.md](docs/research/32x-verification-findings.md).
- Whole-library testing against Genesis Plus GX, PicoDrive and BlastEm:
  [md-oracle-testing-strategy.md](docs/research/md-oracle-testing-strategy.md).
- What is still missing compared with Genesis Plus GX, BlastEm and ares:
  [md-feature-parity.md](docs/research/md-feature-parity.md).

## Arcade games: Capcom CPS1 (this fork)

Games like Street Fighter II, Final Fight, Ghouls'n Ghosts, 1941, Captain Commando, The King of Dragons, Cadillacs and Dinosaurs, or The Punisher, in
all their versions that work in MAME (227). Open the `.zip` file of the game, with the name that it has in MAME (`sf2.zip`, `ffight.zip`). Don't
unpack it. A version of a game that only has some of the files (`sf2j.zip`) also needs the file of the main version (`sf2.zip`) in the same folder.
No BIOS is needed.

- **Emulation:** the 68000 and the Z80, the picture chips (CPS-A and CPS-B, with the differences of each game, ported from
  [MAME](https://github.com/mamedev/mame)), and the sound: YM2151 with OKI 6295, or QSound in stereo. The pictures of test programs are the same as MAME's for
  all the versions.
- **Input:** up to 4 players, with the buttons of each game. 5 is the coin, and 1 is start. The dials of Forgotten Worlds have two keys. You can
  change the keys in Settings → Arcade → Input.
- **Switches:** difficulty, lives, free play... with their names: Game → Game Settings.
- **Picture:** 4:3 like on the real screen, or the exact pixels. Vertical games are turned by themselves.
- **Tools:** cheats, save states, rewind, movies, Lua, and the debugger for both processors: breakpoints, steps (also backwards for the 68000),
  disassembly with the names of the board's registers, call stack, trace logger, profiler, watch, memory viewer (with freeze and unfreeze) and memory
  search.
- **Not yet:** other boards (CPS2 and CPS3, Neo Geo...), and the windows for tiles, sprites, colors, events and registers in the debugger.

Every test, with its sources: [arcade-verification-findings.md](docs/research/arcade-verification-findings.md).

## Nintendo 64 (this fork)

Cartridges as `.z64`, `.n64` or `.v64`, also in `.zip` and `.7z`. No file of the console is needed. The graphics card draws the pictures: it
needs a recent driver with Vulkan.

- **Emulation:** the core of [ares](https://github.com/ares-emulator/ares) with [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp) (see
  [AresN64](AresN64/README.md)): both processors, and the graphics chip with the same calculations as the real one. No plugins. NTSC and PAL,
  with or without the Expansion Pak.
- **Input:** 4 controllers with the analog stick and vibration (Rumble Pak), and the mouse.
- **Saves:** the memory of the cartridge, which is known for the games that were sold, and a Controller Pak (`.mpk` files, like in other
  emulators) for each controller.
- **Picture:** the resolution of the console, or 2, 4 or 8 times more: Settings → Nintendo 64 → Video.
- **Tools:** GameShark codes, save states, rewind, movies, Lua, and the debugger for both processors (the VR4300, and the RSP with its
  vectors): breakpoints, steps (also backwards for the main processor), disassembly with the names of the console's registers, call stack,
  trace logger, profiler, watch, memory viewer (with freeze and unfreeze) and memory search. The addresses are the ones of the console
  (`$80000000` for the work RAM, `$B0000000` for the cartridge). Games are slower while the debugger's window is open.
- **Not yet:** the 64DD and the Transfer Pak, steps backwards for the RSP, and the windows for tiles, sprites, colors, events and registers in
  the debugger.

Every test, with its sources: [n64-verification-findings.md](docs/research/n64-verification-findings.md).

## Sony PlayStation (this fork)

Discs as `.cue` (with its `.bin` files), `.chd` or `.ccd`, `.m3u` for the games that have several discs, and programs as `.exe`. Most games
work without the BIOS of the console: a free one ([OpenBIOS](https://github.com/grumpycoders/pcsx-redux)) is built in. Some games work
better with the original one: select your file (`scph5501.bin`, for example) in Settings → PlayStation.

- **Emulation:** the core of [Mednafen](https://mednafen.github.io) (see [MednafenPsx](MednafenPsx/README.md)): the processor with its 3D
  calculations (GTE), the graphics chip, the sound, the movies, and the disc drive with music. The picture has the resolution of the console.
- **Input:** DualShock (with its sticks and vibration), digital controller, mouse, neGcon, and the light guns GunCon and Justifier, for 2
  players.
- **Saves:** 2 memory cards for each game (`.mcr` files, like in the other emulators). For a game with several discs: Game → Change Disc.
- **Tools:** GameShark codes, save states, rewind, movies, Lua, and the debugger: breakpoints, steps (also backwards), disassembly with the
  names of the console's registers, call stack, trace logger, profiler, watch, memory viewer (with freeze and unfreeze) and memory search.
  The addresses are the ones of the console (`$80000000` for the work RAM), like in the other PlayStation emulators. Games stay fast while
  the debugger is open (not with the trace logger).
- **Not yet:** the multitap (more than 2 players), pictures with a higher resolution, `.pbp` files, and the windows for tiles, sprites, colors,
  events and registers in the debugger.

Every test, with its sources: [psx-verification-findings.md](docs/research/psx-verification-findings.md).

## Sega Dreamcast (this fork)

Discs as `.gdi` (with all its files), `.cdi`, `.chd` or `.cue`, `.m3u` for the games that have several discs, and programs as `.elf`. Most
games work without the BIOS of the console. If a game doesn't start, select the file `dc_boot.bin` in Settings → Dreamcast.

- **Emulation:** the core of [Flycast](https://github.com/flyinghead/flycast) (see [Flycast](Flycast/README.md)): the SH-4 processor, the
  graphics chip, the sound with its ARM7, the disc drive, and the console's memory and clock. A graphics card with DirectX 11 is needed.
- **Input:** controller (with the analog stick and the triggers of your gamepad, and vibration), arcade stick, mouse and light gun, for 4
  players.
- **Saves:** one memory card (VMU) for each controller. For a game with several discs: Game → Change Disc.
- **Picture:** up to 3840x2880 pixels, widescreen, and accurate transparency: Settings → Dreamcast → Video.
- **Speed:** a faster processor (up to 300%) and a faster disc, for games that are also slow on the console: Settings → Dreamcast →
  Speed.
- **Games made by fans** (with KallistiOS) work, too: they use the processor's virtual memory, which has its own tests.
- **Tools:** cheats (decoded CodeBreaker codes), save states, rewind, movies, Lua, and the debugger for both processors (the SH-4 with its
  floating point registers, and the ARM7 of the sound): breakpoints, steps, disassembly with the names of the registers, call stack,
  trace logger, profiler, watch, memory viewer (with freeze and unfreeze) and memory search. The addresses are the ones of the
  console (`$8C000000` for the work RAM). Games stay fast while the debugger is open (not with the trace logger).
- **Not yet:** steps backwards and the windows for tiles, sprites, colors, events and registers in the debugger, the console's keyboard and
  microphone, network, and arcade games (Naomi, Atomiswave).

Every test, with its sources: [dreamcast-verification-findings.md](docs/research/dreamcast-verification-findings.md).

## Sega Saturn (this fork)

Discs as `.cue` (with its `.bin` or `.iso` files), `.ccd` or `.chd`, and `.m3u` for the games that have several discs. The BIOS of the
console is needed: `mpr-17933.bin` (USA and Europe) or `sega_101.bin` (Japan). The program asks for it the first time; it can be
inside a `.zip` file.

- **Emulation:** the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which comes from
  [Mednafen](https://mednafen.github.io) (see [BeetleSaturn](BeetleSaturn/README.md)): both SH-2 processors, the graphics chips
  (VDP1 and VDP2), the sound with its 68000, the CD drive with music and videos, and the clock.
- **Input:** control pad, mouse and light gun, for 2 players.
- **Saves and cartridges:** the console's memory, a cartridge for saved games, and the 1 MB and 4 MB RAM cartridges, selected by itself for
  the games that need them. For a game with several discs: Game → Change Disc.
- **Tools:** Action Replay cheats, save states, rewind, movies, Lua, and the debugger for the 3 processors: breakpoints, steps (also
  backwards), disassembly with the names of the registers, call stack, trace logger, profiler, watch, memory viewer (with freeze) and
  memory search. The addresses are the ones of the console (`$06000000` for the work RAM), like in the other Saturn emulators.
  The windows for tiles, sprites, colors, events and registers don't work with the Saturn yet.
- **Settings:** Settings → Saturn (region, language, cartridge, controllers, video). If a game stops or doesn't start, try
  "Accurate" for the processor cache.

Every test, with its sources: [saturn-verification-findings.md](docs/research/saturn-verification-findings.md).

## Atari (this fork)

### Atari 2600

Cartridge games (`.a26`, `.bin`, also in `.zip`/`.7z`).

- **Emulation:** 6507 cycle by cycle (unofficial instructions and decimal mode included), TIA picture,
  collisions and sound (ported from [Stella](https://stella-emu.github.io)), RIOT; NTSC, PAL, SECAM
  and PAL60, detected for each game.
- **Cartridges:** 2K, 4K and the bank switching types of commercial and homebrew games (F8, F6, F4 and
  their Superchip versions, FA, E0, E7, FE, 3F, 3E, UA, CommaVid, DPC, Supercharger, and more),
  detected from the ROM. Cartridges with an ARM processor (DPC+, CDF, BUS...) are not supported yet.
- **Input:** joystick, paddles and driving controller (mouse or keys), keypad, and the console's
  switches. The controller each game needs is selected by itself.
- **Tools:** cheats, save states, rewind, movies, netplay, the debugger (breakpoints, assembler, trace
  logger, code/data logger, memory with freeze, tile, palette and register viewers, event viewer), Lua.
- **Settings:** Settings → Atari.

### Atari 7800

Cartridge games (`.a78`, and `.bin` files of known games; also in `.zip`/`.7z`). No BIOS is needed.

- **Emulation:** 6502C with its slow accesses to TIA and RIOT, MARIA (all the graphics modes, DMA timing,
  interrupts), TIA and POKEY sound; NTSC and PAL. The accesses of the CPU, the pixels and the sound of
  random programs are the same as in the circuit of the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer)
  core.
- **Cartridges:** up to 52 KB without bank switching, SuperGame (with RAM, 9 banks...), Activision, Absolute, bank
  sets, 1 or 2 POKEY chips. Souper, the YM2151, the High Score Cartridge and the Expansion Module
  are not supported yet.
- **Input:** joystick with 2 buttons (or the 2600's controllers), light gun (mouse), and the console's
  switches with Pause.
- **Tools and settings:** the same as for the 2600, with viewers for MARIA's registers, POKEY and the
  display lists' memory.

### Atari Lynx

Cartridge games (`.lnx`, `.lyx`) and programs (`.o`), also in `.zip`/`.7z`. The boot ROM (`lynxboot.img`) is optional: it
only adds the start screen.

- **Emulation:** 65C02, Suzy (sprites with scaling, stretching, tilting and collisions, math) and Mikey (display, 8
  timers, 4 stereo channels, serial port), ported from [Gearlynx](https://github.com/drhelius/Gearlynx), with the
  speed of the memory measured on recordings of a real console.
- **Cartridges:** all the sizes, LNX and LNX2 headers, save RAM and EEPROMs.
- **Input:** the 9 buttons. The picture and the directions are turned for the games that are played with the console
  on its side.
- **Tools and settings:** the same as for the 2600, with a viewer for the pictures and the collision buffer in memory.

Every test, with its sources: [atari-verification-findings.md](docs/research/atari-verification-findings.md).

## Nintendo DS (this fork)

Games (`.nds`, also in `.zip`/`.7z`). No BIOS or firmware files are needed.

- **Emulation:** the core of [melonDS](https://github.com/melonDS-emu/melonDS), unmodified (see [MelonDS](MelonDS/README.md)):
  both processors, 2D and 3D graphics, sound, clock, and the save memory of the cartridges (`.sav`).
- **Input:** the 12 buttons, the touch screen (left mouse button on the bottom screen), noise in the microphone, and closing the
  console.
- **Screens:** one above the other, or side by side.
- **Tools:** Action Replay cheats, save states, rewind, movies, Lua, and the debugger for both processors: breakpoints, steps
  (also backwards), disassembly, call stack, trace logger, profiler, watch, memory viewer (with freeze) and memory search.
  The windows for tiles, sprites, colors, events and registers don't work with the DS yet.
- **Not supported:** Wi-Fi, games that only work on the DSi, GBA cartridges in the second slot.
- **Settings:** Settings → DS (keys, screens, and the language, color and birthday that games read from the console).

Every test, with its sources: [nds-verification-findings.md](docs/research/nds-verification-findings.md).

## Tests and corrections

What was found and fixed in the consoles that MesenCE already had, and in the Genesis, Sega CD and 32X:

| System | Area | Result |
|---|---|---|
| NES | OAM DMA scheduler (TLA+ model + test ROM) | **Fixed:** OAM DMA restarted when a duplicated DMC DMA landed inside it |
| NES | PPU (UndefinedBehaviorSanitizer) | **Fixed:** sprite index −1 led to out-of-bounds reads in the HD Pack Builder |
| NES | CPU vs 2.56M SingleStepTests | Clean (divergences documented) |
| Game Boy | Interrupts (TLA+ model + scenarios) | **Fixed:** `EI; HALT` with an interrupt pending returned past the HALT |
| Game Boy | SM83 CPU vs 500k SingleStepTests | Clean (divergences documented) |
| NES + GB | Save states (509 test ROMs) | Clean |
| Mega Drive | New core: 68000 vs 317k SingleStepTests, synthetic cartridges vs BlastEm and expected values, the whole library (1,130 titles) against Genesis Plus GX, PicoDrive and BlastEm | 1,119 agree or differ for a reviewed reason; 11 flagged; see below |
| Sega CD | New add-on: Mode 1 cases without the BIOS, 7 BIOS versions, 31 discs | Every disc reaches its title screen, gameplay or FMV |
| 32X | New add-on: SH-2 vs 68,140 SingleStepTests (the `sh4` suite's SH-2 encodings), Sega's Mars Check Program (159 of 161) | 41 of 42 titles run with Sega's BIOS (the 42nd fails the BIOS's own check) |

Details: [docs/research/](docs/research/). Start with
[formal-verification-tla-lean.md](docs/research/formal-verification-tla-lean.md),
[nes-verification-findings.md](docs/research/nes-verification-findings.md) and
[gb-verification-findings.md](docs/research/gb-verification-findings.md).
To build and test, see [CLAUDE.md](CLAUDE.md) (Nix dev shell + `mise` tasks); to contribute, see
[CONTRIBUTING.md](CONTRIBUTING.md).

## Releases

The Windows version is on the [releases page](https://github.com/Suikoden4Fans/MesenSP/releases). Help → Check for updates finds the
new ones. What changed: [CHANGELOG.md](CHANGELOG.md).

Super Mesen Plus had the name MesenCE before version 2.2.1.3. The settings and saves are still used: nothing has to be copied.

The original MesenCE, without the additional consoles, is on [its own releases page](https://github.com/nesdev-org/MesenCE/releases), also
for Linux and macOS. It is a community-managed fork, created to maintain and expand Mesen into the future.

## Compiling

See [COMPILING.md](COMPILING.md)

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md)

## License

Super Mesen Plus is a modified version of MesenCE. Both are available under the GPL V3 license.  Full text here:
<http://www.gnu.org/licenses/gpl-3.0.en.html>

Copyright (C) 2014-2026 Sour, 2026 contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
