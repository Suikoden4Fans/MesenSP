# Super Mesen Plus 2.2.1.6

By Shadow501. For Windows 10 and 11 (64-bit). Unzip the file and start `Super Mesen Plus.exe`.

## Fixed: "View in Memory Viewer" closed the program

In the debugger of the Dreamcast and the Saturn, a right-click on an instruction → **View in Memory Viewer** closed the program. This is corrected. The menus of the debugger also show the complete addresses of the Dreamcast now (`$8C31B2B6`).

## Fixed: Dreamcast games made by fans (since 2.2.1.5)

Some games that fans made or converted for the Dreamcast became slow after a few minutes. This was a mistake of the emulator, and not of the games. It is corrected:

- No more black screens for a long time, and no more cuts in the music.
- The texts and pictures stay correct. Before, some letters were wrong after a few minutes.
- These games load faster.
- No more short stops when something new happens in the game (all Dreamcast games).

Save states of older versions work. If a state was saved while the screen was already black, use an older state, or the game's own save.

The options in Settings → Dreamcast → **Speed** are not needed for these games anymore: you can set the processor back to 100%.

## Not yet

- Sega Dreamcast: step back in the debugger, the keyboard and microphone of the console, network, and arcade games (Naomi, Atomiswave).
- Sega Saturn: other controllers (3D control pad, multitap...).
- Nintendo DS: Wi-Fi, and games that only work on the DSi.
- Dreamcast, Saturn and Nintendo DS: the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenSP/blob/master/CHANGELOG.md).

## Thanks

The Sega Dreamcast uses the core of [Flycast](https://github.com/flyinghead/flycast). The Sega Saturn uses the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which comes from [Mednafen](https://mednafen.github.io). The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses [melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. Super Mesen Plus is a modified version of [MesenCE](https://github.com/nesdev-org/MesenCE), which is made by Sour and its contributors. Please don't report problems of this version to them.
