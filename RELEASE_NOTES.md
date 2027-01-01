# Super Mesen Plus 2.2.1.9

By Shadow501. For Windows 10 and 11 (64-bit). Unzip the file and start `Super Mesen Plus.exe`.

## Fixed: a message instead of the first start of a new version

Some users saw "could not launch because of missing dependencies" when they started a new version for the first time ("... because it is being used by another process"). Another program used one of its files at this moment: OneDrive, a virus scanner, or Super Mesen Plus itself, when it was started twice. Now it waits for the file. If the file stays in use, the message says what to do.

## New console: Nintendo 64 (since 2.2.1.8)

- Open your game with File → Open: `.z64`, `.n64` or `.v64`, also in a `.zip` or `.7z` file.
- **No BIOS is needed**, and no plugins.
- The graphics card draws the pictures with **Vulkan**. If there is no picture, install the newest driver of your graphics card.
- **Sharper pictures:** 2, 4 or 8 times the resolution of the console, in Settings → **Nintendo 64** → Video.
- **Controllers** for 4 players, with the stick and vibration, and the mouse. You can change the keys in Settings → Nintendo 64 → Input.
- **Saves:** the memory of the cartridge, and a Controller Pak for each controller (`.mpk` files, like in the other emulators).
- Save states, rewind, movies, and cheats (GameShark codes).

## The tools work with the Nintendo 64, too

- **Debugger** for both processors (the main one, and the RSP for graphics and sound): breakpoints, steps (also backwards for the main processor), disassembly with the names of the console's registers, all the registers, call stack, trace logger, profiler, watch and Lua scripts.
- **Memory Viewer** with Freeze and Unfreeze, and **Memory Search**.
- The addresses are the ones of the console (`$80000000`), like in the other Nintendo 64 emulators.
- Games are slower while the debugger's window is open. Close it to play at full speed.

## Not yet

- Nintendo 64: the 64DD (disk drive), the Transfer Pak, and step back for the RSP in the debugger.
- Sony PlayStation: more than 2 players (multitap), a higher resolution, and `.pbp` files.
- Sega Dreamcast: step back in the debugger, the keyboard and microphone of the console, network, and arcade games (Naomi, Atomiswave).
- Sega Saturn: other controllers (3D control pad, multitap...).
- Nintendo DS: Wi-Fi, and games that only work on the DSi.
- Nintendo 64, PlayStation, Dreamcast, Saturn and Nintendo DS: the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenSP/blob/master/CHANGELOG.md).

## Thanks

The Nintendo 64 uses the core of [ares](https://github.com/ares-emulator/ares) with [paraLLEl-RDP](https://github.com/Themaister/parallel-rdp). The Sony PlayStation uses the core of [Mednafen](https://mednafen.github.io) and the BIOS of [PCSX-Redux](https://github.com/grumpycoders/pcsx-redux) (OpenBIOS). The Sega Dreamcast uses the core of [Flycast](https://github.com/flyinghead/flycast). The Sega Saturn uses the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which also comes from Mednafen. The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses [melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. Super Mesen Plus is a modified version of [MesenCE](https://github.com/nesdev-org/MesenCE), which is made by Sour and its contributors. Please don't report problems of this version to them.
