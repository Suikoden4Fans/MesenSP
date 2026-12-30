# Super Mesen Plus 2.2.1.3

By Shadow501. For Windows 10 and 11 (64-bit). Unzip the file and start `Super Mesen Plus.exe`.

## New name and new icon: Super Mesen Plus

This program had the name MesenCE before. Your settings, saves and save states are still used: you don't need to copy anything.

## New console: Sega Dreamcast

- Discs as `.gdi`, `.cdi`, `.chd`, `.cue` and `.m3u`. Most games don't need the BIOS of the console. If a game doesn't start, select your `dc_boot.bin` in Settings → Dreamcast.
- Controller (with the analog stick and triggers of your gamepad, and vibration), arcade stick, mouse and light gun for 4 players, a memory card for each controller, and games with several discs (Game → Change Disc).
- Save states, rewind, movies and cheats (CodeBreaker codes, decoded).
- Higher resolutions (up to 3840x2880) and widescreen: Settings → Dreamcast → Video.
- Memory viewer with Freeze and Unfreeze, and memory search. The addresses are the ones of the console (8C000000...).
- Debugger for both processors (SH-4 and ARM7): breakpoints, steps, the code with the names of the registers, floating point numbers, call stack, trace logger, watch and Lua scripts. Games stay fast while it is open (not with the trace logger).
- A graphics card with DirectX 11 is needed.

## Corrected

- An empty `.cue` file doesn't stop the application anymore.
- The memory search uses less memory.

## Not yet

- Sega Dreamcast: step back in the debugger, the keyboard and microphone of the console, network, and arcade games (Naomi, Atomiswave).
- Sega Saturn: other controllers (3D control pad, multitap...).
- Nintendo DS: Wi-Fi, and games that only work on the DSi.
- Dreamcast, Saturn and Nintendo DS: the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenSP/blob/master/CHANGELOG.md).

## Thanks

The Sega Dreamcast uses the core of [Flycast](https://github.com/flyinghead/flycast). The Sega Saturn uses the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which comes from [Mednafen](https://mednafen.github.io). The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses [melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. Super Mesen Plus is a modified version of [MesenCE](https://github.com/nesdev-org/MesenCE), which is made by Sour and its contributors. Please don't report problems of this version to them.
