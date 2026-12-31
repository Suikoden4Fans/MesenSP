# PlayStation: what was checked, and what was found

The console (`Core/PSX`) uses the PlayStation core of Mednafen 1.32.1 (`MednafenPsx/`, with the small changes of
`patches/mesen.patch`). These checks are for everything around it (discs, controllers, memory cards, picture, save states, cheats,
memory viewer, frozen memory), for what the engine expects from the program that uses it, and a comparison of the engine with
recordings of a real console.

## How it is checked

`mise run test:psx`:

1. The files in `MednafenPsx/src` are Mednafen's, plus the patch (`MednafenPsx/vendor.py check`).
2. Ten programs written for this (`tests/PSX/src`): polygons with textures and transparency, video modes (all the widths, 240, 256
   and 480 lines, 24-bit colors, NTSC and PAL), controllers, memory cards, a disc, sound, the processor with its geometry unit,
   memory, and movie blocks. One of them is on a disc too, with a track of data and one of music (`.cue`, `.ccd`, `.chd`). They start with
   the built-in BIOS (OpenBIOS) and contain no code from Sony. Each one runs for 90 frames with input (the disc: 600). The pictures, the
   memory and the sound must be the recorded ones, also with garbage in new memory.
3. `psx-check features`: buttons, sticks and vibration of 2 controllers (digital, DualShock), keyboard, mouse, neGcon, GunCon and
   Justifier (position of the beam) in both ports; pictures of all the video modes with 3 settings; cheats of all types; bytes frozen in the
   work RAM, the scratchpad, the video RAM and the sound RAM, while the processor, the DMA and the graphics chip write to them; the
   memory viewer (values, addresses, changes that the program and the picture show); memory cards (new, saved, files of other sizes, no
   card, games with 2 discs); disc formats, damaged and foreign files; discs of other consoles; a BIOS of each region; a change of disc,
   with a disc that is missing; save states of 9 programs in the same console, in a new one, and after another console has used the
   engine; damaged states; and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads and rewinds.
4. `mise run test:ui-addresses`: the addresses that the application shows and the user types.

There are no commercial games in the tests, and no BIOS from Sony.

## Comparison with a real console

The programs of [ps1-tests](https://github.com/JaCzekanski/ps1-tests) come with the text or the picture that a real console gave. They were
built here with a small replacement of the SDK that they need, and run with OpenBIOS. They aren't in this repository.

| Program | Result |
|---|---|
| `gte/test-all` | The same: 1150 of 1150 |
| `gpu/clipping`, `quad`, `rectangles`, `texture-flip`, `texture-overflow`, `triangle`, `uv-interpolation`, `vram-to-vram-overlap` | The same picture |
| `gpu/mask-bit`, `dma/memory-transfer` | The same text |
| `gpu/lines` | 64 pixels are different |
| `gpu/clut-cache` | 1 line is different |
| `gpu/transparency` | Only the part of the video RAM that isn't used is different |
| `mdec` (movies) | 15-bit: at most 1 of 31, 24-bit: at most 3 of 255 |

Limits of the engine that these programs show (not changed, games don't depend on them): a program that runs in the scratchpad or in the
registers isn't stopped by an exception; some exceptions of `SWC0`, `SWC2` and `SWC3`; the DMA bits of the graphics chip's status
while it draws; transfers to the movie decoder with less than 32 words, and the timing of its status.

## Findings

### P1. The engine only has one console

- **Problem:** all its state is in global variables, like in the engines of the Saturn and the Dreamcast. MesenSP creates the new
  console before it deletes the old one, and the history viewer uses a second one.
- **Solution:** `PsxCore` keeps the state, the memory cards and the discs of the consoles that aren't in use.
- **Test:** "2 consoles in turns", "save states", "second console" while the first one runs in its own thread.

### P2. Programs for the other type of television had no picture

- **Problem:** Mednafen shows a message instead of the picture when a program selects PAL on an NTSC console, or the opposite. Fan
  translations and conversions do this.
- **Fix** (in the patch): the lines of the picture depend on the video mode that the program selects.
- **Test:** `modes.exe` uses both types.

### P3. Pictures with 480 lines

- **Problem:** the console draws the even and the odd lines in turns. Shown one after the other, the picture shakes.
- **Solution:** 3 settings: blend (the default: parts that don't move have all the lines, parts that move only use the new ones), weave,
  and one half at a time. **Judgment call:** a real television shows something between these.
- **Found by the test "save states: modes":** after a change of the width in this mode, lines of the old picture stayed for one frame. The lines
  of another width are now replaced. **Fixed.**

### P4. DualShock: L3 and R3 while the sticks are off

- **Reproduction:** the controller's sticks are off (the Analog key), hold L3.
- **Problem:** the engine sent the button to the game. The controller can't do this in digital mode: the bits of L3 and R3 are always 1
  (nocash's PSX specifications, "Controllers - Standard Digital/Analog Controllers").
- **Fix:** `PsxCore` doesn't give these buttons to the engine while the sticks are off.
- **Test:** "buttons: DualShock without sticks".

### P5. Several conditions in a row in cheats

- The GameShark's `D0`-`D4` and `E0`-`E3` codes use the next code only if something is true. When the next code is a condition too, both
  must be true (DuckStation does the same). The first version skipped only one code: with `D0`, `D0`, `80`, the last code was used when the
  first condition was wrong. **Fixed** (test "cheats").

### P6. After loading a state, the controller had the sticks of the moment before

- **Problem:** `PsxCore` asks the engine whether the sticks are on after each frame. After loading a state, the first frame used the
  answer from before. **Fixed:** `PsxEngine::LoadState` asks again (test "save states: input").

### P7. Memory cards had the same name for all the games

- **Reproduction:** open two games one after the other: both used `_1.mcr`.
- **Cause:** the name was only set for games with several discs. **Fixed** (test "memory cards: no files for the other games"). A game with
  several discs uses the name of its first disc.

### P8. Discs of other consoles

- A `.cue` file doesn't say which console it is for. The Saturn's code showed the messages for all the discs that weren't for the
  Dreamcast. The order is now Dreamcast, Saturn, PlayStation, then the consoles that MesenCE already had, and the message for a disc
  that no console knows comes at the end (test "other files", and the Saturn's test for damaged files).

### P9. The Saturn's messages after its console was deleted

- **Problem:** the PlayStation reads discs with the Saturn's code, which sends its messages to the last Saturn console, even after this one
  was deleted. A damaged disc after a Saturn game could have stopped the application. **Fixed:** `SaturnCore` takes back the address
  when it is deleted. Found by reading the code.

### P10. The built-in BIOS

- [OpenBIOS](https://github.com/grumpycoders/pcsx-redux) (MIT license) starts games without Sony's BIOS. Its authors have a list of games
  that work with it. **Judgment call:** it's used when no file with a BIOS is found, instead of a message. The user's own BIOS is
  better for some games: Settings → PlayStation.
- The intro of the BIOS is skipped by default. The place of the call is the same in all of Sony's versions; in OpenBIOS it is found by its
  shape, like in Beetle PSX.

### P11. Not a bug: the frozen memory's check showed errors

- "frozen memory: work RAM, written by the processor" was wrong for 3 bytes of 32: the test program itself never wrote these
  bytes (`swl` and `swr` with other addresses). The program now writes all of them first. The same for the DMA's block, which had no
  room for its last results.

### P12. Not a bug: "disc 2 in the drive" stopped

- The disc program waited for the answer to its command, and took the "end of the track" of the music for it. A real console would have
  done the same. The program now waits for the right type of answer.
