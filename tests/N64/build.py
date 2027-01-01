#!/usr/bin/env python3
"""Builds the Nintendo 64 test programs from src/ into programs.zip (needs GCC and the binutils for MIPS).

  python3 tests/N64/build.py [folder for the files]

Compiler: gcc-12-mipsel-linux-gnu of Debian and Ubuntu (or another one: PREFIX and GCC below, in the environment).

Each cartridge starts with libdragon's own boot program (ipl3_compat, by Giovanni Bajo and the libdragon contributors, public domain:
https://github.com/DragonMinded/libdragon/tree/preview/boot), which isn't Nintendo's. It is in src/boot.bin: bytes $40 to $FFF of
boot/bin/ipl3_compat.z64.

The results are in the repository: this is only needed after a change in src/. Another version of the compiler can make other
programs, then the results in expected.txt must be recorded again.
"""
import os, struct, subprocess, sys, tempfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "src")
PREFIX = os.environ.get("PREFIX", "mipsel-linux-gnu-")
GCC = os.environ.get("GCC", PREFIX + "gcc-12")

# Values of TEST in main.c
TESTS = ["processor", "video", "graphics", "rsp", "sound", "input", "saves", "writes", "memory"]

# Types of saves: the header of homebrew cartridges has them ("ED", see "ROM Header" in the N64brew wiki)
SAVES = {"none": 0, "eeprom4k": 1, "eeprom16k": 2, "sram": 3, "flash": 5, "sram128k": 6}


def build_program(folder, files, *options):
	base = os.path.join(folder, "program")
	flags = "-EB -march=vr4300 -mabi=32 -mno-abicalls -fno-pic -msoft-float -G0 -mno-shared -O2 -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -fno-strict-aliasing -Wall -Wextra -Wno-unused-function -Wno-main".split()
	sources = [os.path.join(SRC, name) for name in files]
	subprocess.run([GCC, *flags, *options, "-Wl,-EB", "-Wl,-T," + os.path.join(SRC, "test.ld"), "-Wl,--build-id=none", *sources, "-o", base + ".elf"], check=True)
	subprocess.run([PREFIX + "objcopy", "-O", "binary", base + ".elf", base + ".bin"], check=True)
	with open(base + ".bin", "rb") as f:
		return f.read()


def build_cartridge(program, name, save="none", region="E"):
	with open(os.path.join(SRC, "boot.bin"), "rb") as f:
		boot = f.read()
	assert len(boot) == 0x1000 - 0x40
	header = bytearray(0x40)
	struct.pack_into(">4I", header, 0, 0x80371240, 0x0000000F, 0x80000400, 0x0000144C)
	header[0x20:0x34] = ("MesenSP " + name).upper().encode()[:20].ljust(20)
	header[0x3B:0x3F] = b"NED" + region.encode()
	header[0x3F] = SAVES[save] << 4
	cartridge = (bytes(header) + boot + program).ljust(0x101000, b"\xFF")
	# Values that the "writes" program copies
	return cartridge + bytes((i * 167 + (i >> 8) * 59 + 13) & 0xFF for i in range(0x2000))


def swap(data, order):
	"""Files with another order of the bytes"""
	out = bytearray(len(data))
	for i, position in enumerate(order):
		out[i::len(order)] = data[position::len(order)]
	return bytes(out)


def main():
	folder = sys.argv[1] if len(sys.argv) > 1 else None
	files = {}
	with tempfile.TemporaryDirectory() as temp:
		for index, name in enumerate(TESTS):
			program = build_program(temp, ("start.s", "main.c", "rsp.s", "math.c"), "-DTEST=%d" % index)
			if name == "saves":
				for save in SAVES:
					if save != "none":
						files["saves-" + save + ".z64"] = build_cartridge(program, save, save)
				continue
			files[name + ".z64"] = build_cartridge(program, name)
			if name in ("video", "sound"):
				files[name + "-pal.z64"] = build_cartridge(program, name + " PAL", region="P")
			if name == "memory":
				files["memory.n64"] = swap(files["memory.z64"], (3, 2, 1, 0))
				files["memory.v64"] = swap(files["memory.z64"], (1, 0))
		files["debug.z64"] = build_cartridge(build_program(temp, ("debug.s",)), "debug")

	with zipfile.ZipFile(os.path.join(HERE, "programs.zip"), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
		for name, content in files.items():
			archive.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), content, zipfile.ZIP_DEFLATED)
			if folder:
				os.makedirs(folder, exist_ok=True)
				with open(os.path.join(folder, name), "wb") as f:
					f.write(content)
	print(len(files), "programs,", os.path.getsize(os.path.join(HERE, "programs.zip")), "bytes")


if __name__ == "__main__":
	main()
