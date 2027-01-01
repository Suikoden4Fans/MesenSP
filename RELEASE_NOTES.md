# Super Mesen Plus 2.2.1.10

By Shadow501. For Windows 10 and 11 (64-bit). Unzip the file and start `Super Mesen Plus.exe`.

## New: arcade games (Capcom CPS1)

- Street Fighter II, Final Fight, Ghouls'n Ghosts, 1941, Captain Commando, The King of Dragons, Cadillacs and Dinosaurs, The Punisher... with their different versions: 227 in all.
- Open the `.zip` file of the game with File → Open. **Don't unpack it, and don't rename it:** the names are the ones of MAME (`sf2.zip`).
- **No BIOS is needed.**
- Some versions only have a part of the files. They also need the main version in the same folder: for example, `sf2j.zip` needs `sf2.zip`. A message says which file is missing.
- **Keys:** 5 = coin, 1 = start, arrows, and A S D F for the buttons. Street Fighter II: A S D for the punches, Z X C for the kicks. You can change them in Settings → **Arcade** → Input, for up to 4 players.
- **Difficulty, lives, free play...:** Game → Game Settings.
- The picture has the shape of the real screen (4:3). You can change it in Settings → Arcade → Video.
- Save states, rewind, movies and cheats.

## The tools work with the arcade games, too

- **Debugger** for both processors (the 68000, and the Z80 for the sound): breakpoints, steps (also backwards for the 68000), disassembly with the names of the board's registers, call stack, trace logger, profiler, watch and Lua scripts.
- **Memory Viewer** with Freeze and Unfreeze, and **Memory Search**.

## Better debugger for the Genesis, Sega CD and 32X

- Breakpoints stopped one instruction too early. Now they stop at the right one.
- The disassembly of the 68000 is new: addresses with their registers (`$10(A5)`), names of functions and registers, and the values beside the instructions.
- "Step over" and the call stack also work for calls with a long distance (`BSR.W`).
- Run one frame, run one line, run to interrupt, and **step back** work now.

All consoles: in rare cases, the game stopped by itself while a debugger window was open. This is fixed.

## Not yet

- Arcade: other boards (CPS2, CPS3, Neo Geo...).
- Nintendo 64: the 64DD (disk drive), the Transfer Pak, and step back for the RSP in the debugger.
- Sony PlayStation: more than 2 players (multitap), a higher resolution, and `.pbp` files.
- Sega Dreamcast: step back in the debugger, the keyboard and microphone of the console, network, and arcade games (Naomi, Atomiswave).
- Sega Saturn: other controllers (3D control pad, multitap...).
- Nintendo DS: Wi-Fi, and games that only work on the DSi.
- Arcade, Nintendo 64, PlayStation, Dreamcast, Saturn and Nintendo DS: the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenSP/blob/master/CHANGELOG.md).

## Thanks

The arcade games use parts of [MAME](https://github.com/mamedev/mame). The Nintendo 64 uses the core of [ares](https://github.com/ares-emulator/ares) with [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp). The Sony PlayStation uses the core of [Mednafen](https://mednafen.github.io) and the BIOS of [PCSX-Redux](https://github.com/grumpycoders/pcsx-redux) (OpenBIOS). The Sega Dreamcast uses the core of [Flycast](https://github.com/flyinghead/flycast). The Sega Saturn uses the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which also comes from Mednafen. The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses [melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. Super Mesen Plus is a modified version of [MesenCE](https://github.com/nesdev-org/MesenCE), which is made by Sour and its contributors. Please don't report problems of this version to them.
