# The application: findings

The windows, the settings, the start and the updates of Super Mesen Plus. The consoles have their own files.

### A1. "Missing dependencies" at the first start of a new version

- **Report** (1 January 2027, with a picture of the message): "could not launch because of missing dependencies [...] `MesenCore.dll` [...] The process
  cannot access the file because it is being used by another process." The folder of the settings was inside of OneDrive's folder. The next
  start worked.
- **Cause:** the `.exe` contains the libraries, and writes them into the folder of the settings if the ones there aren't those of this version.
  Windows doesn't load a library while another program can write to it. That is possible right after an update:
  - The application was started twice. The first start takes some seconds without a window. In this time, the second one tried to load the
    file that the first one still wrote.
  - OneDrive or a virus scanner opened the new file.
- **Second problem, found while reading the code:** if another program had the old library open (a window of the previous version, or OneDrive, which
  sent it), the new one couldn't be written. This was ignored, and the new application used the library of the previous version.
- **Change** (`UI/Utilities/DependencyHelper.cs`): a second start waits until the first one has written the files. A library that is in use is loaded
  as soon as it is free (up to 20 seconds). An old library that is open gets another name (Windows allows this), and is deleted at a later
  start. If nothing helps, the message says which file is in use and what to do.
