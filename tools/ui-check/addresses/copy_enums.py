"""copy_enums.py FOLDER OUT: copies some enums of the application's interop files to one file (see addresses.csproj)"""
import pathlib
import re
import sys

folder, out = map(pathlib.Path, sys.argv[1:3])
source = "\n".join(path.read_text(encoding="utf-8-sig").replace("\r\n", "\n") for path in sorted(folder.glob("*.cs")))
text = "using System;\nnamespace Mesen.Interop\n{\n"
for name in ("MemoryType", "CpuType", "ConsoleType", "RomFormat", "DebuggerFlags", "ByteCodeFormat"):
    text += re.search(rf"^\t(\[Flags\]\n\t)?public enum {name}\b.*?^\t}}\n", source, flags=re.S | re.M).group(0)
out.write_text(text + "}\n", encoding="utf-8")
