# Super Mesen Plus 2.2.1.4

By Shadow501. For Windows 10 and 11 (64-bit). Unzip the file and start `Super Mesen Plus.exe`.

## Dreamcast games are smooth now

- With rewind on, every Dreamcast game stopped for a very short time, 2 times each second: the picture was jerky, and the music could stop. This is corrected. Saturn and Nintendo DS games are smoother too.
- The automatic save state (every 5 minutes) doesn't stop the game anymore.
- Rewind needs less memory, for all consoles.
- Tools → History Viewer has its normal speed with Dreamcast and Saturn games.

## New: faster processor and faster disc for the Dreamcast

Some games are also slow on a real Dreamcast, or they stop the music while they load (for example ports made by fans). Settings → Dreamcast → **Speed** has two options for them:

- **Processor (SH-4):** 125% to 300% of the real speed.
- **Fast disc:** shorter loading times.

You can change them while the game is running. If a game has a problem, go back to the normal values.

## Not yet

- Sega Dreamcast: step back in the debugger, the keyboard and microphone of the console, network, and arcade games (Naomi, Atomiswave).
- Sega Saturn: other controllers (3D control pad, multitap...).
- Nintendo DS: Wi-Fi, and games that only work on the DSi.
- Dreamcast, Saturn and Nintendo DS: the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenSP/blob/master/CHANGELOG.md).

## Thanks

The Sega Dreamcast uses the core of [Flycast](https://github.com/flyinghead/flycast). The Sega Saturn uses the core of [Beetle Saturn](https://github.com/libretro/beetle-saturn-libretro), which comes from [Mednafen](https://mednafen.github.io). The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses [melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the [k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. Super Mesen Plus is a modified version of [MesenCE](https://github.com/nesdev-org/MesenCE), which is made by Sour and its contributors. Please don't report problems of this version to them.
