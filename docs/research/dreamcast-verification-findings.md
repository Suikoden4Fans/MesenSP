# Dreamcast: what was checked, and what was found

The console (`Core/Dreamcast`) uses the core of Flycast (`Flycast/`, commit `b515623`, with the small changes of
`patches/mesen.patch`). This project doesn't check the accuracy of Flycast itself: these checks are for everything around it
(discs, controllers, memory cards, picture, save states, cheats, memory viewer, frozen memory), and for what the engine expects from
the program that uses it.

## How it is checked

`mise run test:dreamcast`:

1. The files in `Flycast/src` are Flycast's, plus the patch (`Flycast/vendor.py check`).
2. Six programs written for this (`tests/Dreamcast/src`): polygons with textures and the 3 kinds of transparency, a picture drawn by the
   processor, controllers with memory cards, clock and vibration, sound with a program for the sound processor, a disc, and memory. One
   of them is on discs in 5 formats: a GD-ROM with 5 tracks (`.gdi`, `.m3u`, `.cue`, `.chd`) and a normal CD with 2 sessions (`.cdi`). The
   engine's own BIOS starts them: they contain no code from Sega. Each one runs for 90 frames with input. The memory and the sound must
   be the recorded ones, normally and with the memory viewer. The graphics card draws the pictures, so that they can be a little
   different on another computer: the colors of 300 parts of the last picture must be the recorded ones, with a small margin.
3. `dreamcast-check features`: buttons, stick and triggers of 4 controllers, keyboard, analog axes of XInput and DirectInput gamepads,
   arcade stick, mouse, light gun (position of the beam, reload), vibration; memory cards (new card, saved data, files, other
   devices connected while the game runs), clock of the console and of the memory card; cheats with conditions; bytes frozen
   in 6 places while the program writes to them; the memory viewer (values, addresses, changes of the data, of the program itself and
   of a texture); the 5 disc formats with the frequencies of the disc's music, 13 damaged or foreign files; a game with 2 discs; save
   states of 7 programs in the same console, in a new one, and after another console has used the engine; damaged states;
   8 video settings; and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads and rewinds.
4. On Windows, before a new version: the programs run with DirectX 11 (on Microsoft's software driver, there is no graphics card
   there), and a script opens the application's windows on one of GitHub's machines, uses them, and takes pictures, which are then
   looked at.

There are no commercial games in the tests, and no BIOS: the console's own BIOS couldn't be tried during the development.

## Findings

### D1. A crash when the application closes: two classes with the same name

- **Reproduction:** any program that uses the engine and ends normally: `Segmentation fault` in `VideoRenderer::~VideoRenderer`.
- **Cause:** Flycast and MesenCE both have a class called `Emulator`. The linker keeps one `Emulator::~Emulator()` for both, without any
  message: the end of Flycast's object ran the code for MesenCE's. `CheatManager` had the same problem, and `Renderer`
  (with its table of virtual functions) would have had it on Windows only.
- **Fix:** the build options rename Flycast's classes (`Emulator=FlycastEmulator`...). There is no name in both sets of object files anymore
  (compared with `nm`).

### D2. The engine only has one console

- **Problem:** all its state is in global variables. MesenCE creates the new console before it deletes the old one when the
  game changes, and the history viewer uses a second console while the first one waits.
- **Solution:** `DreamcastCore` keeps the state and the memory cards of the consoles that aren't in use, and gives the engine to the
  one that needs it.
- **Test:** "save states: ... replaced console", and "second console" while the first one runs in its own thread.

### D3. The engine's protection of the memory would stop the application on Windows

- **Problem:** the engine protects the pages of its memory to see the writes to translated programs and textures. Its own handler of
  these errors ends the process when an error isn't for it. The application is a .NET program, which has other errors of this
  kind, and handles them itself.
- **Solution:** `DreamcastHost` has its own handler, which only takes the errors for the engine's memory, and leaves the others to the
  handlers that come after it.

### D4. After loading a state in a new console, the picture stayed black for programs that don't use the 3D chip

- **Reproduction:** `dreamcast-check features states`: `memory.elf` and the discs, "new console: picture".
- **Cause:** when a program draws the picture itself, the engine only shows it again after a write to it. A program that has drawn
  its picture before the state doesn't do this.
- **Fix:** the state says whether the last picture was drawn like this (`isDirectPicture`). If so, the picture is taken from the video memory
  after loading.

### D5. The sound wasn't the same for the second game of a process

- **Reproduction:** `dreamcast-check programs`: the discs' music, when another disc was played before.
- **Cause:** the position in the current sector of the music wasn't reset for a new game. Nobody can hear this, but movies and recorded
  tests need the same sound each time.
- **Fix:** `sgc_if.cpp` (in the patch).

### D6. The date of the console

- **Problem:** the engine reads the computer's clock when the console is turned on, and each time that a game reads the clock of a memory
  card. A movie would play differently on another day.
- **Fix:** MesenCE gives the time of the start (it is in the movies), and the time that has passed is counted with the console's clocks.

### D7. Frozen bytes

- The recompiled programs write directly to the memory: there is no place where each write could be stopped. The bytes that the user
  freezes are checked every 448 clocks of the processor (2.2 microseconds), and put back when the program has changed them. A program that
  writes a value and reads it back at once can still see its own value.

### D8. An empty `.cue` file stopped the application (all consoles)

- **Reproduction:** open an empty file called `empty.cue`: `Segmentation fault` in `CdReader::LoadCue` (the PC Engine's reader, also in
  the original MesenCE).
- **Fix:** files without tracks aren't opened.

### D9. On Windows, the application stopped as soon as a game started

- **Reproduction:** open any disc with the first Windows build of the complete application: access violation in the engine's
  `BlockManager` (`sh4Dynarec` is null), found with `cdb` on one of GitHub's machines. The engine alone worked there.
- **Cause:** some files of the engine only register an object when the program starts (the recompiler of the main processor is one of them).
  Nobody calls them by name, so that Microsoft's linker leaves them out of the application when they come from a library.
- **Fix:** `InteropDLL.vcxproj` links the complete library (`/WHOLEARCHIVE:Flycast.lib`).

## Judgment calls

- **Keyboard:** the same keys move the stick and the D-pad. Most games use one of them, or both for the same thing. Each one can have its
  own keys in the settings.
- **Cable:** composite by default, like in Flycast: some games don't start with a VGA cable.
- **BIOS:** the engine's own one by default, or the console's when `dc_boot.bin` is there.
- **Resolution:** the console's (640x480) by default, so that the picture is the same as on a Dreamcast.
- **Saved data:** one memory card for each game and controller (`<game>.A1.vmu`...), with the name of the first disc, in the same
  format as other emulators (128 KB).

## Not done

- The debugger's windows (the memory viewer and the memory search work).
- Light gun: after loading a state, the position can be one pixel away from the one of the first time (the engine always moves it
  a little, and this isn't a part of its states).
- Keyboard and microphone of the console, modem and network, arcade games (Naomi, Atomiswave).
- Linux arm64, macOS: not tested. The engine uses its interpreter there (slow), and macOS has no picture.
