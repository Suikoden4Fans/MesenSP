# The application: findings

The windows, the settings, the start and the updates of Super Mesen Plus. The consoles have their own files.

### A1. "Missing dependencies" at the first start of a new version

- **Report** (1 January 2027, with a picture of the message): "could not launch because of missing dependencies [...] `MesenCore.dll` [...] The process
  cannot access the file because it is being used by another process." The folder of the settings was inside of OneDrive's folder. The next
  start worked.
- **Cause:** the `.exe` contains the libraries, and writes them into the folder of the settings if the ones there aren't those of this version.
  Windows doesn't load a library while another program can write to it. Right after an update, OneDrive or a virus scanner can open the new file
  for a moment.
- **Reproduction** (Windows Server 2025, version 2.2.1.7): while another program had `MesenCore.dll` open for writing for 6 seconds, the start showed
  the same message. Which program it was on the user's computer isn't known.
- **Not the cause:** the application, started twice (0, 200, 400 and 700 ms apart, with files that had to be unpacked). The second one closed, as
  it should. The new version still waits in this case, because on a slow computer, the second one could find a file that isn't complete.
- **Second problem, found while reading the code:** if another program had the old library open (a window of the previous version, or OneDrive, which
  sent it), the new one couldn't be written. This was ignored, and the new application would use the library of the previous version.
- **Change** (`UI/Utilities/DependencyHelper.cs`): a second start waits until the first one has written the files. A library that is in use is loaded
  as soon as it is free (up to 20 seconds). An old library that is open gets another name (Windows allows this), and is deleted at a later
  start. If nothing helps, the message says which file is in use and what to do.
- **Check** (on Windows, with the window's texts and the files after each start): in use for 6 seconds: it starts after them. The old library open in
  another program, or in a window of version 2.2.1.7: the new one is there after the start, and the old one is gone after the next start. In use
  for a longer time, or an old library that can't get another name: the new message. Normal start: as before.

### A2. The debugger's windows used the console while the game was running, and the game stopped by itself

- **Found** by the picture of a test on Windows: "Run one frame" in the window of the sound processor (Z80) stopped in the middle of an instruction.
- **Reproduction** (`mise run test:md-debugger` and `test:arcade`, "steps while a window uses the debugger"): a second thread asks the debugger to stop the
  emulation many times, like the windows do for each thing that they read, and compares the console's clock at the start and at the end. With the previous code, the
  clock went on in 2 of 89,245 cases, and steps of the Z80 ended too early.
- **Cause** (`Debugger::SleepUntilResume`, the same in Mesen and MesenCE):
  1. A window waits until "the execution is stopped" is true. When a stop ends, the emulation's thread sets it to false a moment after its last look at the
     requests. A window that came in this moment didn't wait: it read or changed the breakpoints, labels or memories while the game was running.
  2. After the emulation had stopped for a window, the code looked at the number of requests again, to know if it was a stop for the user. When the window was
     already done, there was none: the game stayed stopped, as if the user had paused it.
- **Change:** the emulation's thread looks at the requests once more after it has said that it continues, and only looks once before it stops. The same for the pauses
  for save states and for the start of a game (`Emulator::EndThreadPause`). The steps of the 68000 and the Z80 that come at the same time as a request wait for the
  next instruction, not for the next access to the memory.
- **Check:** the same tests, and "debugger used by several threads while the game runs", with a third thread that pauses the emulation.
