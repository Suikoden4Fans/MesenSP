# Super Mesen Plus 2.2.1.7

By Shadow501. For Windows 10 and 11 (64-bit). Unzip the file and start `Super Mesen Plus.exe`.

## New console: Sony PlayStation

- Open your game with File → Open: `.cue`, `.chd` or `.ccd`. For a game with several discs, open a `.m3u` file, or use Game → **Change Disc**.
- **No BIOS is needed** for most games: a free one (OpenBIOS) is built in. If a game has a problem, use the BIOS of your console: Settings → **PlayStation** → BIOS.
- **Controllers** for 2 players: DualShock with its sticks and vibration, digital controller, mouse, neGcon, and the light guns GunCon and Justifier. You can change the keys in Settings → PlayStation → Input.
- **2 memory cards** for each game. The files have the format of the other emulators (`.mcr`).
- Save states, rewind, movies, and cheats (GameShark codes).

## The tools work with the PlayStation, too

- **Debugger:** breakpoints, steps (also backwards), disassembly with the names of the console's registers, all the registers (also the ones for 3D), call stack, trace logger, profiler, watch and Lua scripts.
- **Memory Viewer** with Freeze and Unfreeze, and **Memory Search**.
- The addresses are the ones of the console (`$80010000`), like in the other PlayStation emulators.

## Corrected

- Sega Saturn: a disc that can't be read, opened after another game, could close the program.
- Debugger of the Dreamcast, Saturn and Nintendo DS: "run to line" sometimes stopped on the same line again.

## Not yet

- Sony PlayStation: more than 2 players (multitap), a higher resolution, and `.pbp` files.
- Sega Dreamcast: step back in the debugger, the keyboard and microphone of the console, network, and arcade games (Naomi, Atomiswave).
- Sega Saturn: other controllers (3D control pad, multitap...).
- Nintendo DS: Wi-Fi, and games that only work on the DSi.
- PlayStation, Dreamcast, Saturn and Nintendo DS: the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenSP/blob/master/CHANGELOG.md).

## Thanks

The Sony PlayStation uses the core of [Mednafen](https://mednafen.github.io) and the BIOS of [PCSX-Redux](https://github.com/grumpycoders/pcsx-redux) (OpenBIOS). The Sega Dreamcast uses the core of [Flycast](https://github.com/flyinghead/flycast). The Sega Saturn uses the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which also comes from Mednafen. The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses [melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. Super Mesen Plus is a modified version of [MesenCE](https://github.com/nesdev-org/MesenCE), which is made by Sour and its contributors. Please don't report problems of this version to them.
