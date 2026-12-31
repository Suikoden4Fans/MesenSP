#!/usr/bin/env python3
"""Builds the PlayStation test programs from src/ into programs.zip (needs GCC and the binutils for MIPS, and MAME's chdman).

  python3 tests/PSX/build.py [folder for the files]

Compiler: gcc-12-mipsel-linux-gnu of Debian and Ubuntu (or another one: PREFIX and GCC below, in the environment).

The programs are PS-X EXE files: the emulator can start them without a disc. One of them is also on a disc, which has a track with
data and one with music. The disc is there in all the formats that the core can read.

The results are in the repository: this is only needed after a change in src/. Another version of the compiler can make other
programs, then the results in expected.txt must be recorded again.
"""
import importlib.util, os, struct, subprocess, sys, tempfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "src")
PREFIX = os.environ.get("PREFIX", "mipsel-linux-gnu-")
GCC = os.environ.get("GCC", PREFIX + "gcc-12")

# The music and the error correction codes of the sectors are the same as on the Saturn's disc
spec = importlib.util.spec_from_file_location("saturn_build", os.path.join(HERE, "..", "Saturn", "build.py"))
saturn = importlib.util.module_from_spec(spec)
spec.loader.exec_module(saturn)

# Values of TEST in main.c
PROGRAMS = ["polygons", "modes", "input", "cards", "disc", "sound", "processor", "writes", "memory", "movie"]

# Programs in assembly: src/NAME.s
ASSEMBLY = ["debug"]

DATA_SECTORS = 400
FIRST_PATTERN = 200  # sectors with the values that the disc's program checks
SILENCE = 150  # sectors between the tracks, and before the first one
BOOT_FILE = "SLUS_999.99"


def build_program(sources, folder, options=()):
	base = os.path.join(folder, "program")
	flags = "-march=mips1 -mabi=32 -mno-abicalls -fno-pic -msoft-float -G0 -mno-shared -EL -O2 -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -fno-strict-aliasing -Wall -Wextra -Wno-unused-function -Wno-unused-const-variable -Wno-main".split()
	sources = [os.path.join(SRC, name) for name in sources]
	subprocess.run([GCC, *flags, *options, "-Wl,-T," + os.path.join(SRC, "test.ld"), "-Wl,--build-id=none", *sources, "-lgcc", "-o", base + ".elf"], check=True)
	subprocess.run([PREFIX + "objcopy", "-O", "binary", base + ".elf", base + ".bin"], check=True)
	with open(base + ".bin", "rb") as f:
		program = f.read()
	program += bytes(-len(program) % 2048)
	header = bytearray(2048)
	header[0:8] = b"PS-X EXE"
	# Start, value of GP, address, size, stack
	struct.pack_into("<4I", header, 0x10, 0x80010000, 0x80018000, 0x80010000, len(program))
	struct.pack_into("<I", header, 0x30, 0x801FFF00)
	return bytes(header) + program


def both(value, size):
	"""ISO 9660: little endian, then big endian"""
	return value.to_bytes(size, "little") + value.to_bytes(size, "big")


def directory_entry(name, sector, size, is_folder=False):
	date = bytes([126, 12, 31, 12, 0, 0, 0])
	extra = struct.pack(">HHH2sB5x", 0, 0, 0x8D55 if is_folder else 0x0D55, b"XA", 0)  # CD-ROM XA
	length = 33 + len(name) + (1 - len(name) % 2) + len(extra)
	entry = bytes([length, 0]) + both(sector, 4) + both(size, 4) + date + bytes([2 if is_folder else 0, 0, 0]) + both(1, 2) + bytes([len(name)]) + name
	return entry + bytes(1 - len(name) % 2) + extra


def build_data(program):
	"""Sectors of 2048 bytes: a file system (ISO 9660) with the program, then the values that it reads"""
	files = [("SYSTEM.CNF;1", ("BOOT = cdrom:\\%s;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFF00\r\n" % BOOT_FILE).encode()), (BOOT_FILE + ";1", program)]
	root = 20
	sectors = {}
	position = root + 1
	entries = directory_entry(b"\x00", root, 2048, True) + directory_entry(b"\x01", root, 2048, True)
	for name, content in sorted(files):
		entries += directory_entry(name.encode(), position, len(content))
		for i in range(0, len(content), 2048):
			sectors[position] = content[i:i + 2048]
			position += 1
	assert position <= FIRST_PATTERN
	sectors[root] = entries

	path_table = bytes([1, 0]) + struct.pack("<IH", root, 1) + b"\x00\x00"
	path_table_be = bytes([1, 0]) + struct.pack(">IH", root, 1) + b"\x00\x00"
	sectors[18] = path_table
	sectors[19] = path_table_be

	text = lambda value, size: value.encode().ljust(size)
	date = b"2026123112000000" + b"\x00"
	volume = b"\x01CD001\x01\x00" + text("PLAYSTATION", 32) + text("MESENSP TESTS", 32) + bytes(8) + both(DATA_SECTORS, 4) + bytes(32)
	volume += both(1, 2) + both(1, 2) + both(2048, 2) + both(len(path_table), 4) + struct.pack("<II", 18, 0) + struct.pack(">II", 19, 0)
	volume += (bytes([34, 0]) + both(root, 4) + both(2048, 4) + bytes([126, 12, 31, 12, 0, 0, 0, 2, 0, 0]) + both(1, 2) + b"\x01\x00")
	volume += text("", 128) + text("", 128) + text("", 128) + text("PLAYSTATION", 128) + text("", 37 * 3) + date * 4 + b"\x01\x00"
	volume = volume.ljust(1024, b"\x00") + b"CD-XA001"
	sectors[16] = volume
	sectors[17] = b"\xFFCD001\x01"

	data = bytearray()
	for sector in range(DATA_SECTORS):
		if sector >= FIRST_PATTERN:
			data += struct.pack("<512I", *[(sector * 0x01010101 + i * 0x00070003) & 0xFFFFFFFF for i in range(512)])
		else:
			data += sectors.get(sector, b"").ljust(2048, b"\x00")
	return bytes(data)


def build_raw_sector(data, address, is_last=False):
	"""CD-ROM XA (mode 2, form 1): sync, address, type of the sector, data, checksum, error correction codes"""
	sector = bytearray(2352)
	sector[0:12] = b"\x00" + b"\xFF" * 10 + b"\x00"
	sector[16:24] = bytes([0, 0, 0x89 if is_last else 0x08, 0]) * 2
	sector[24:24 + 2048] = data
	edc = 0
	for byte in sector[16:2072]:
		edc = (edc >> 8) ^ saturn.EDC[(edc ^ byte) & 0xFF]
	struct.pack_into("<I", sector, 2072, edc)
	# The address isn't a part of the codes
	saturn.add_parity(sector, 86, 24, 2, 86, 2076)
	saturn.add_parity(sector, 52, 43, 86, 88, 2248)
	sector[12:16] = bytes([saturn.to_bcd(address // 75 // 60), saturn.to_bcd(address // 75 % 60), saturn.to_bcd(address % 75), 2])
	return bytes(sector)


def build_cue(data_name, music_name):
	return ('FILE "%s" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n'
		'FILE "%s" BINARY\r\n  TRACK 02 AUDIO\r\n    PREGAP 00:02:00\r\n    INDEX 01 00:00:00\r\n' % (data_name, music_name)).encode()


def build_clonecd(track, music):
	"""CloneCD files: the whole disc in raw sectors, the subchannels, and a text file that describes the disc"""
	text, _, subchannels = saturn.build_clonecd(bytes(DATA_SECTORS * 2048), music)
	return text, track + bytes(SILENCE * 2352) + music, subchannels


def main():
	folder = sys.argv[1] if len(sys.argv) > 1 else None
	files = {}
	assert saturn.DATA_SECTORS == DATA_SECTORS and saturn.SILENCE == SILENCE
	with tempfile.TemporaryDirectory() as temp:
		for index, name in enumerate(PROGRAMS):
			files[name + ".exe"] = build_program(("start.s", "main.c"), temp, ["-DTEST=%d" % index])
		for name in ASSEMBLY:
			files[name + ".exe"] = build_program((name + ".s",), temp)

		data = build_data(files["disc.exe"])
		track = b"".join(build_raw_sector(data[i * 2048:(i + 1) * 2048], i + 150, i == DATA_SECTORS - 1) for i in range(DATA_SECTORS))
		music = saturn.build_music()
		files["disc.cue"] = build_cue("disc.bin", "music.raw")
		files["disc.bin"] = track
		files["music.raw"] = music
		files["clone.ccd"], files["clone.img"], files["clone.sub"] = build_clonecd(track, music)
		for name in ("disc.cue", "disc.bin", "music.raw"):
			with open(os.path.join(temp, name), "wb") as f:
				f.write(files[name])
		chd = os.path.join(temp, "compressed.chd")
		subprocess.run(["chdman", "createcd", "-i", os.path.join(temp, "disc.cue"), "-o", chd], check=True, stdout=subprocess.DEVNULL)
		with open(chd, "rb") as f:
			files["compressed.chd"] = f.read()

	with zipfile.ZipFile(os.path.join(HERE, "programs.zip"), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
		for name, content in files.items():
			archive.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), content, zipfile.ZIP_DEFLATED)
			if folder:
				os.makedirs(folder, exist_ok=True)
				with open(os.path.join(folder, name), "wb") as f:
					f.write(content)
	print(len(PROGRAMS) + len(ASSEMBLY), "programs,", os.path.getsize(os.path.join(HERE, "programs.zip")), "bytes")


if __name__ == "__main__":
	main()
