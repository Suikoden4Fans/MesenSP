#!/usr/bin/env python3
"""Makes files with the names of real arcade games, but with the test programs of this folder inside.

  gen.py OUT_DIR             the games of "mise run test:arcade", in several folders
  gen.py OUT_DIR GAME...     random pictures for these games

The list of the files comes from Core/Arcade/Cps1/Cps1GameList.cpp. The application (and MAME) runs them like the real ones: they are
found by their names.
"""
import math
import pathlib
import random
import re
import struct
import sys
import zipfile
import zlib

HERE = pathlib.Path(__file__).resolve().parent
GAME_LIST = HERE.parents[1] / "Core/Arcade/Cps1/Cps1GameList.cpp"
REGIONS = ["Program", "Graphics", "SoundProgram", "Samples", "ExtraGraphics", "Clock"]

SCRIPT = 0x10000
TABLES = 0x1C000
RANDOM_WORDS = 0x20000
VIDEO_RAM = 0x900000


def parse_values(text):
	"""One line of the list -> Python values."""
	text = re.sub(r"//.*", "", text).strip().rstrip(",")
	text = text.replace("{", "[").replace("}", "]").replace("false", "False").replace("true", "True")
	text = re.sub(r"Arcade\w+::(\w+)", r'"\1"', text)
	return eval(text, {})


class GameList:
	def __init__(self, path=GAME_LIST):
		tables, name = {}, None
		for line in path.read_text(encoding="utf-8").split("\n"):
			start = re.search(r"(\w+)\[\] = \{$", line)
			if start:
				name = start.group(1)
				tables[name] = []
			elif line.startswith("};"):
				name = None
			elif name and not line.strip().startswith("//"):
				tables[name].append(parse_values(line))
		self.tables = tables
		self.games = {}
		for values in tables["_games"]:
			game = dict(zip(["name", "parent", "title", "year", "company", "board", "change", "rotation", "inputs", "config", "stars", "regions"], values))
			regions = {}
			for kind, number in zip(REGIONS, game["regions"]):
				if number >= 0:
					size, fill, first, count = tables["_regions"][number]
					regions[kind] = { "size": size, "fill": fill, "parts": tables["_parts"][first:first + count] }
			game["regions"] = regions
			chip, mapper, in2, in3, changes = tables["Configs"][game["config"]]
			names = ["name", "id_address", "id_value", "factor1", "factor2", "result_low", "result_high", "layer_control", "priorities", "palette_control", "layer_masks"]
			game["chip"] = dict(zip(names, tables["ChipsB"][chip]))
			mapper_name, banks, first, count = tables["GraphicsMappers"][mapper]
			game["mapper"] = { "name": mapper_name, "banks": banks, "ranges": tables["GraphicsRanges"][first:first + count] }
			game["in2"], game["in3"], game["changes"] = in2, in3, changes
			self.games[game["name"]] = game


def copy_part(part, size, copy):
	"""Calls copy(slice of the memory, slice of the file) for each byte of the groups."""
	name, crc, file_size, source, offset, length, group, skip, swap = part
	step = group + skip
	for k in range(group):
		start = offset + (group - 1 - k if swap else k)
		count = min(length // group, max(0, (size - start + step - 1) // step))
		if count:
			copy(slice(start, start + count * step, step), slice(source + k, source + k + count * group, group))


def split_region(region, content, files):
	"""Puts the content of a memory in the files of the game."""
	content = bytearray(content) + bytes([region["fill"]]) * (region["size"] - len(content))
	for part in reversed(region["parts"]): #(A file can be at two places: the first one counts)
		data = files.setdefault(part[0], bytearray(part[2]))

		def copy(memory, file):
			data[file] = content[memory]
		copy_part(part, len(content), copy)


def join_region(region, files):
	"""The memory as the board sees it (some files are at several places, or hide others)."""
	content = bytearray([region["fill"]]) * region["size"]
	for part in region["parts"]:
		data = files[part[0]]

		def copy(memory, file):
			content[memory] = data[file]
		copy_part(part, len(content), copy)
	return content


def make_crc_tables():
	forward, backward = [], [0] * 256
	for i in range(256):
		value = i
		for _ in range(8):
			value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
		forward.append(value)
	for i, value in enumerate(forward):
		backward[value >> 24] = ((value << 8) & 0xFFFFFFFF) ^ i
	return forward, backward


CRC_BACKWARD = make_crc_tables()[1]


def set_checksum(data, crc):
	"""Changes the last 4 bytes, so that the file has the checksum of the real one."""
	value = crc ^ 0xFFFFFFFF
	for _ in range(4):
		value = ((value << 8) & 0xFFFFFFFF) ^ CRC_BACKWARD[value >> 24]
	data[-4:] = struct.pack("<I", value ^ zlib.crc32(data[:-4]) ^ 0xFFFFFFFF)
	assert zlib.crc32(data) == crc


class Script:
	"""Steps for main.s"""
	def __init__(self, seed=1):
		self.data = bytearray()
		self.tables = bytearray()
		self.scenes = 0
		self.random = random.Random(seed)

	def add_table(self, data):
		self.tables += data
		return TABLES + len(self.tables) - len(data)

	def word(self, address, value):
		self.data += struct.pack(">HIH", 1, address, value & 0xFFFF)

	def byte(self, address, value):
		self.data += struct.pack(">HIH", 2, address, value & 0xFF)

	def fill(self, address, pairs, mask1=0xFFFF, set1=0, mask2=0xFFFF, set2=0):
		source = RANDOM_WORDS + self.random.randrange(0, 0x20000 - pairs * 4 + 1, 2)
		self.data += struct.pack(">HIHIHHHH", 3, address, pairs - 1, source, mask1, set1, mask2, set2)

	def scene(self, frames=4):
		self.data += struct.pack(">HH", 4, frames)
		self.scenes += 1

	def read(self, address):
		self.data += struct.pack(">HI", 5, address)

	def read_byte(self, address):
		self.data += struct.pack(">HI", 6, address)

	def copy(self, address, source, words):
		self.data += struct.pack(">HIIH", 7, address, source, words - 1)

	def wait(self, loops):
		self.data += struct.pack(">HH", 8, loops)

	def get(self):
		return bytes(self.data) + struct.pack(">H", 0)


def random_graphics(size, seed):
	"""Groups of 8 pixels: transparent, one color, or random."""
	rng = random.Random(seed)
	out = bytearray()
	solid = [bytes(0xFF if color & (1 << plane) else 0 for plane in range(4)) for color in range(16)]
	for _ in range(size // 4096):
		block = bytearray(rng.randbytes(4096))
		for i in range(0, 4096, 4):
			kind = rng.random()
			if kind < 0.4:
				block[i:i + 4] = b"\xFF\xFF\xFF\xFF"
			elif kind < 0.7:
				block[i:i + 4] = solid[rng.randrange(16)]
		out += block
	return out


def make_game(game, script, sound=b"", samples=b"", seed=1, graphics=None, code="main.bin"):
	"""Returns the files of the game."""
	files = {}
	program = bytearray(0x40000)
	main = (HERE / code).read_bytes()
	program[:len(main)] = main
	data = script.get()
	assert len(data) <= TABLES - SCRIPT and len(script.tables) <= RANDOM_WORDS - TABLES, "the script is too long"
	program[SCRIPT:SCRIPT + len(data)] = data
	program[TABLES:TABLES + len(script.tables)] = script.tables
	program[RANDOM_WORDS:] = random.Random(seed).randbytes(len(program) - RANDOM_WORDS)
	content = {
		"Program": program,
		"Graphics": graphics if graphics is not None else random_graphics(game["regions"]["Graphics"]["size"], seed),
		"SoundProgram": sound,
		"Samples": samples
	}
	for kind, region in game["regions"].items():
		split_region(region, content.get(kind, b""), files)
	assert join_region(game["regions"]["Program"], files)[:len(program)] == program, game["name"] + ": the program isn't complete"
	return files


def write_zip(path, files, others={}):
	with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=1) as out:
		for name, data in list(files.items()) + list(others.items()):
			info = zipfile.ZipInfo(name, (2027, 1, 1, 0, 0, 0))
			info.compress_type = zipfile.ZIP_DEFLATED
			out.writestr(info, bytes(data))


def picture_script(game, seed, scenes=16):
	"""Random content for the picture: layers, sprites, colors, and the registers of both chips."""
	rng = random.Random(seed)
	script = Script(seed)
	chip_a = 0x800100
	chip_b = 0x8001C0 if game["change"] == "Sf2ee" else 0x800140
	chip = game["chip"]
	#The first writes: the video RAM is random, and then some parts change in each scene
	for page in range(6):
		script.fill(VIDEO_RAM + page * 0x8000, 0x2000)

	masks = [mask for mask in chip["layer_masks"] if mask]
	for scene in range(scenes):
		#Pages of 16 KB: 3 layers, sprites and lines, colors
		pages = list(range(12))
		rng.shuffle(pages)
		bases = [page * 0x40 for page in pages[:5]]
		for layer in range(3):
			if rng.random() < 0.6:
				#Codes of the tiles: often in the range that the game's ROMs have
				ranges = [r for r in game["mapper"]["ranges"] if r[0] & (2 << layer)]
				shift = [0, 1, 3][layer]
				limit = max([(r[2] >> shift) for r in ranges] + [0xFF])
				mask = 0xFFFF
				while mask > limit and rng.random() < 0.9:
					mask >>= 1
				script.fill(VIDEO_RAM + bases[layer] * 256, 0x1000, mask, rng.choice([0, 0, rng.randrange(0x10000) & limit & ~mask]), 0x01FF if rng.random() < 0.8 else 0xFFFF)
		#Sprites: x, y, code, attributes (sometimes with blocks, and sometimes with the end of the list)
		sprites = VIDEO_RAM + bases[3] * 256 + rng.randrange(8) * 0x800
		count = rng.choice([256, 256, 200, 64, 10])
		for i in range(0, count, 64):
			address = sprites + i * 8
			pairs = min(64, count - i) * 2
			script.fill(address, pairs, 0x01FF, 0, 0xFFFF if rng.random() < 0.3 else rng.choice([0x7F, 0x037F, 0x337F, 0x0F7F, 0xFFFF]))
			#(The y position and the code are in the other words)
		if count < 256:
			script.word(sprites + count * 8 + 6, 0xFF00)
		colors = VIDEO_RAM + bases[4] * 256 + rng.randrange(4) * 0x400
		script.fill(colors, 0xC00 // 2)

		#CPS-A
		script.word(chip_a + 0x00, (sprites - VIDEO_RAM) // 256 | rng.choice([0, 0, 0x9000, rng.randrange(8)]))
		for layer in range(3):
			script.word(chip_a + 2 + layer * 2, bases[layer] | rng.choice([0, 0x9000]) | (rng.randrange(0x40) if rng.random() < 0.2 else 0))
			script.word(chip_a + 0x0C + layer * 4, rng.randrange(0x10000))
			script.word(chip_a + 0x0E + layer * 4, rng.randrange(0x10000))
		script.word(chip_a + 0x08, bases[3] | rng.randrange(0x40))
		for reg in range(0x18, 0x22, 2):
			script.word(chip_a + reg, rng.randrange(0x10000))
		control = 0x000E | rng.choice([0, 0, 1]) | (0x8000 if rng.random() < 0.25 else 0)
		if rng.random() < 0.1:
			control &= ~rng.choice([0x04, 0x08])
		script.word(chip_a + 0x22, control)

		#CPS-B
		order = [0, 1, 2, 3]
		rng.shuffle(order)
		if rng.random() < 0.2:
			order = [rng.randrange(4) for _ in range(4)]
		layers = sum(layer << (6 + i * 2) for i, layer in enumerate(order))
		for mask in masks:
			if rng.random() < 0.9:
				layers |= mask
		script.word(chip_b + chip["layer_control"], layers)
		for address in chip["priorities"]:
			if address >= 0:
				script.word(chip_b + address, rng.choice([0, 0xFFFF, rng.randrange(0x10000), 1 << rng.randrange(16)]))
		if chip["palette_control"] >= 0:
			script.word(chip_b + chip["palette_control"], rng.choice([0x3F, 0x3F, rng.randrange(1, 0x40)]))
		script.word(chip_a + 0x0A, (colors - VIDEO_RAM) // 256)
		script.scene()
	return script


def raster_script(game, seed, scenes=12):
	"""Changes of the registers while the picture is drawn, with the interrupts for a line (Ganbare! Marine Kun)"""
	rng = random.Random(seed)
	script = picture_script(game, seed, 1)
	for scene in range(scenes):
		for i in range(3):
			script.word(0x80010C + i * 4, rng.randrange(0x10000))
		writes = []
		for i in range(rng.randrange(1, 8)):
			kind = rng.random()
			if kind < 0.7:
				writes.append((0x80010C + rng.randrange(6) * 2, rng.randrange(0x10000)))
			elif kind < 0.8:
				writes.append((0x800100 + rng.choice([2, 4, 6]), rng.randrange(12) * 0x40))
			elif kind < 0.9:
				writes.append((0x800150 + rng.randrange(2) * 2, 0x8000 | rng.randrange(8, 100))) #Starts a counter
			else:
				writes.append((0x80014E, rng.randrange(0x200)))
		table = b"".join(struct.pack(">IH", *write) for write in writes) + bytes(4)
		address = script.add_table(table)
		script.word(0xFF8020, 0)
		script.word(0xFF8022, 0)
		script.word(0xFF8022, address & 0xFFFF)
		script.word(0xFF8020, address >> 16)
		for i in range(2):
			script.word(0x800150 + i * 2, rng.choice([0x1FF, rng.randrange(1, 262), rng.randrange(1, 262)]))
		script.word(0x80014E, rng.randrange(0x200))
		script.scene()
		#The counters
		for i in range(3):
			script.read(0x800150)
			script.read(0x800152)
			script.wait(rng.randrange(1, 300))
	return script


def register_script(game, seed):
	"""Reads all the registers, with random values in the ones of the CPS-B chip, and the addresses where the copies have a protection."""
	rng = random.Random(seed)
	script = Script(seed)
	#The program can't change the picture of this test: the values are only for the reads
	for i in range(4):
		for address in range(0x800000, 0x800200, 2):
			#(A read of the position in the line gives another value at each time)
			if address != 0x80014E or game["board"] != "Cps1Raster":
				script.read(address)
		for address in (0x201200, 0x281200, 0x200000, 0x180000, 0x1F7040, 0x1F0000, 0x57A2B0, 0xF1C000, 0xF1C002, 0xF1C004, 0xF18100, 0xFC0000, 0xF00000, 0xF00100, 0xE00000, 0xE00010, 0xFEFF00, 0xFEFF80):
			script.read(address)
		for address in range(0x800140, 0x800180, 2):
			if address != 0x80017A:
				script.word(address, rng.randrange(0x10000))
		if i % 2:
			for address in range(0x8001C0, 0x800200, 2):
				script.word(address, rng.randrange(0x10000))
		script.word(0x5762B0, rng.choice([0, 1, 3, 4, 7, 0x17, 0x18]))
		script.word(0xE00000, rng.randrange(0x10000))
		script.word(0xFEFF80, rng.randrange(0x10000))
	script.scene()
	return script


class SoundScript:
	"""Steps for sound.asm"""
	def __init__(self):
		self.data = bytearray()

	def ym(self, register, value):
		self.data += bytes((1, register, value))

	def oki(self, value):
		self.data += bytes((2, value))

	def wait(self, ticks):
		self.data += struct.pack("<BH", 3, ticks)

	def oki_rate(self, high):
		self.data += bytes((4, high))

	def bank(self, bank):
		self.data += bytes((5, bank))

	def read_oki(self):
		self.data += bytes((6,))

	def wait_command(self):
		self.data += bytes((7,))

	def get(self):
		return bytes(self.data) + b"\0"


def random_sound(seed, steps=60):
	"""Random instruments and notes, and voices. Returns the program of the Z80."""
	rng = random.Random(seed)
	script = SoundScript()
	script.oki_rate(1)
	script.ym(0x1B, rng.randrange(4))
	script.ym(0x18, rng.randrange(0x80, 0x100))
	script.ym(0x19, rng.randrange(0x40))
	script.ym(0x19, 0x80 | rng.randrange(0x40))
	for step in range(steps):
		channel = rng.randrange(8)
		script.ym(0x08, channel)
		script.ym(0x20 + channel, 0xC0 | rng.randrange(0x40))
		script.ym(0x28 + channel, rng.randrange(0x10, 0x60))
		script.ym(0x30 + channel, rng.randrange(0x40) << 2)
		script.ym(0x38 + channel, rng.choice([0, 0, rng.randrange(256)]))
		for operator in range(4):
			register = channel + operator * 8
			script.ym(0x40 + register, rng.randrange(0x80))
			script.ym(0x60 + register, rng.randrange(0x10, 0x40))
			script.ym(0x80 + register, rng.choice([0x1F, 0x1F, rng.randrange(0x0C, 0x20)]) | rng.randrange(4) << 6)
			script.ym(0xA0 + register, rng.randrange(0x10) | rng.choice([0, 0x80]))
			script.ym(0xC0 + register, rng.randrange(0x08) | rng.randrange(4) << 6)
			script.ym(0xE0 + register, rng.randrange(0x100))
		if channel == 7:
			script.ym(0x0F, rng.choice([0, 0x80 | rng.randrange(0x20)]))
		script.ym(0x08, channel | rng.randrange(1, 16) << 3)
		if rng.random() < 0.5:
			voice = 1 << rng.randrange(4)
			script.oki(voice << 3)
			script.oki(0x80 | rng.randrange(1, 32))
			script.oki(voice << 4 | rng.randrange(9))
		if rng.random() < 0.2:
			script.read_oki()
			script.bank(rng.randrange(2))
		if rng.random() < 0.1:
			script.oki_rate(rng.randrange(2))
		script.wait(rng.randrange(1, 60))

	program = bytearray((HERE / "sound.bin").read_bytes())
	program += bytes(0x1000 - len(program)) + script.get()
	assert len(program) <= 0x8000, "the sound script is too long"
	return program + bytes(0x10000 - len(program)) + random.Random(seed).randbytes(0x8000)


def random_samples(seed, size=0x40000):
	"""Samples for the OKI 6295: a list of 127 voices, and noise that becomes loud and quiet."""
	rng = random.Random(seed)
	data = bytearray(0x400)
	while len(data) < size:
		strength = rng.randrange(1, 8)
		for _ in range(rng.randrange(50, 400)):
			data.append(rng.choice([rng.randrange(strength + 1), 8 | rng.randrange(strength + 1)]) << 4 | rng.choice([rng.randrange(strength + 1), 8 | rng.randrange(strength + 1)]))
	for voice in range(1, 128):
		start = rng.randrange(0x400, size - 0x3000)
		end = start + rng.randrange(0x40, 0x3000)
		data[voice * 8:voice * 8 + 6] = start.to_bytes(3, "big") + end.to_bytes(3, "big")
	return data[:size]


def command_script(seed, commands=100):
	"""The 68000 sends commands to the sound processor."""
	rng = random.Random(seed)
	script = Script(seed)
	for i in range(commands):
		script.byte(0x800189, rng.randrange(256))
		script.byte(0x800181, 1 + i)
		script.wait(rng.randrange(100, 20000))
	script.scene(rng.randrange(1, 4))
	return script


KABUKI_KEYS = {
	"Wof": (0x01234567, 0x54163072, 0x5151, 0x51),
	"Dino": (0x76543210, 0x24601357, 0x4343, 0x43),
	"Punisher": (0x67452103, 0x75316024, 0x2222, 0x22),
	"Slammast": (0x54321076, 0x65432107, 0x3131, 0x19)
}


def swap_bits(value, key, select, reverse):
	for i in range(4):
		if select & (1 << ((key >> ((3 - i if reverse else i) * 4)) & 7)):
			low, high = 1 << (i * 2), 2 << (i * 2)
			value = (value & ~(low | high)) | ((value & low) << 1) | ((value & high) >> 1)
	return value


def encrypt_byte(value, address, keys, is_opcode):
	"""The opposite of the chip's calculation (MAME: src/mame/capcom/kabuki.cpp)"""
	swap1, swap2, address_key, xor = keys
	select = (address + address_key if is_opcode else (address ^ 0x1FC0) + address_key + 1) & 0xFFFF

	def rotate_right(v):
		return (v >> 1) | ((v & 1) << 7)
	value = rotate_right(swap_bits(value, swap2 >> 16, select >> 8, False))
	value = rotate_right(swap_bits(value, swap2 & 0xFFFF, select >> 8, True))
	value = rotate_right(swap_bits(value ^ xor, swap1 >> 16, select & 0xFF, True))
	return swap_bits(value, swap1 & 0xFFFF, select & 0xFF, False)


def find_opcodes(program, end):
	"""Addresses of the bytes that the Z80 reads as instructions (not as their values)."""
	opcodes, pc = set(), 0
	while pc < end:
		opcodes.add(pc)
		op = program[pc]
		pc += 1
		index = False
		while op in (0xDD, 0xFD):
			index = True
			opcodes.add(pc)
			op = program[pc]
			pc += 1
		if op == 0xCB:
			if index:
				pc += 2 #(The position and the instruction are both read like values)
			else:
				opcodes.add(pc)
				pc += 1
		elif op == 0xED:
			opcodes.add(pc)
			op = program[pc]
			pc += 1 + (2 if op & 0xC7 == 0x43 else 0)
		else:
			if index and (op in (0x34, 0x35, 0x36) or (0x40 <= op < 0xC0 and op != 0x76 and (op & 7 == 6 or 0x70 <= op < 0x78))):
				pc += 1
			if op & 0xC7 in (0x06, 0xC6) or op in (0xD3, 0xDB, 0x10, 0x18, 0x20, 0x28, 0x30, 0x38):
				pc += 1
			elif op in (0x01, 0x11, 0x21, 0x31, 0x22, 0x2A, 0x32, 0x3A, 0xC3, 0xCD) or op & 0xC7 in (0xC2, 0xC4):
				pc += 2
	return opcodes


def encrypt_program(program, end, change):
	"""end: end of the instructions"""
	if change not in KABUKI_KEYS:
		return program
	keys = KABUKI_KEYS[change]
	opcodes = find_opcodes(program, end)
	result = bytearray(program)
	for address in range(0x8000):
		result[address] = encrypt_byte(program[address], address, keys, address in opcodes)
	return result


def qsound_program(game, seed, steps=40):
	"""The program of the Z80 with random voices"""
	rng = random.Random(seed)
	script = bytearray()

	def write(register, value):
		script.extend((1, (value >> 8) & 0xFF, value & 0xFF, register))
	write(0x93, 0x3000)
	write(0xD9, 0x554 + 700)
	write(0xE3, rng.choice([0x288, 0x61A]))
	script.extend((2, 2, 0))
	for step in range(steps):
		voice = rng.randrange(16)
		start, length = rng.randrange(0xC000), rng.randrange(0x400, 0x3000)
		write(((voice - 1) & 15) * 8, 0x8000 | rng.randrange(0x20))
		write(voice * 8 + 1, start)
		write(voice * 8 + 2, rng.randrange(0x200, 0x2000))
		write(voice * 8 + 3, 0x8000)
		write(voice * 8 + 4, rng.choice([0, length // 2]))
		write(voice * 8 + 5, start + length)
		write(voice * 8 + 6, rng.randrange(0x3000))
		write(0x80 + voice, 0x110 + rng.choice([rng.randrange(33), 0x30 + rng.randrange(33)]))
		write(0xBA + voice, rng.randrange(0x2000))
		script.extend((2, rng.randrange(1, 60), 0))
	script.append(0)

	code = (HERE / "qsound.bin").read_bytes()
	program = bytearray(code) + bytes(0x1000 - len(code)) + script
	assert len(program) <= 0x8000, "the sound script is too long"
	program += bytes(0x10000 - len(program)) + random.Random(seed).randbytes(0x8000)
	return encrypt_program(program, len(code) - 8, game["change"])


def debug_sound_program(game):
	"""debug.asm"""
	is_encrypted = game["change"] in KABUKI_KEYS
	code = (HERE / ("debug-qsound.bin" if is_encrypted else "debug-sound.bin")).read_bytes()
	return encrypt_program(code + bytes(0x8000 - len(code)), len(code[:0x200].rstrip(b"\0")), game["change"])


def qsound_samples(seed, size):
	"""Waves with other lengths and strengths"""
	rng = random.Random(seed)
	data = bytearray()
	while len(data) < 0x200000:
		wave = bytes(rng.randrange(256) for _ in range(rng.randrange(8, 200))) if rng.random() < 0.3 else \
			bytes(int(math.sin(i * math.tau / 64) * 100) & 0xFF for i in range(64))
		data += wave * rng.randrange(10, 200)
	return (data * (size // len(data) + 1))[:size]


def shared_ram_script(seed, commands=60):
	"""The 68000 sends commands in the shared memory, and reads the results of the Z80."""
	rng = random.Random(seed)
	script = Script(seed)
	for i in range(commands):
		script.byte(0xF18001 + 0xFFF * 2, rng.randrange(256))
		script.byte(0xF18001, 1 + i)
		script.wait(rng.randrange(100, 20000))
	script.scene(4)
	for i in range(24):
		script.read(0xF1E000 + i * 2)
	return script


def eeprom_script(game, seed, steps=60):
	"""Random commands for the 93C46: everything that it answers goes to the results."""
	rng = random.Random(seed)
	script = Script(seed)
	qsound = game["board"] == "Cps1QSound"
	address = 0xF1C007 if qsound else 0x80017B
	address_bits = 7 if qsound else 6
	data_bits = 8 if qsound else 16

	def pins(select, clock, data):
		script.byte(address, (0x80 if select else 0) | (0x40 if clock else 0) | (1 if data else 0))

	def send(value, count):
		for i in reversed(range(count)):
			bit = (value >> i) & 1
			pins(1, 0, bit)
			pins(1, 1, bit)

	def answer():
		script.read_byte(address)

	def command(code, parameter):
		pins(0, 0, 0)
		pins(1, 0, 0)
		send(4 | code, 3)
		send(parameter, address_bits)

	all_ones = (1 << address_bits) - 1
	for step in range(steps):
		kind = rng.random()
		target = rng.randrange(1 << address_bits) if rng.random() < 0.3 else rng.randrange(4)
		if kind < 0.15:
			command(0, all_ones & ~rng.randrange(1 << (address_bits - 2))) #Allow changes
		elif kind < 0.2:
			command(0, rng.randrange(1 << (address_bits - 2))) #Forbid changes
		elif kind < 0.5:
			command(1, target)
			send(rng.randrange(1 << data_bits), data_bits)
			pins(0, 0, 0)
			for i in range(4): #(Busy for some time)
				pins(1, 0, 0)
				answer()
				script.wait(rng.choice([1, 100, 2000]))
				pins(0, 0, 0)
		elif kind < 0.55:
			command(3, target) #Erase
			pins(0, 0, 0)
			script.wait(rng.choice([1, 10000]))
		elif kind < 0.58:
			command(0, 1 << (address_bits - 2)) #Write everything
			send(rng.randrange(1 << data_bits), data_bits)
			pins(0, 0, 0)
			script.wait(20000)
		elif kind < 0.6:
			command(0, 2 << (address_bits - 2)) #Erase everything
			pins(0, 0, 0)
			script.wait(20000)
		elif kind < 0.65:
			for i in range(rng.randrange(1, 12)): #Anything
				pins(rng.random() < 0.9, rng.random() < 0.5, rng.random() < 0.5)
				answer()
		else:
			command(2, target)
			answer()
			for i in range(data_bits + rng.choice([0, 0, 1, 12])):
				pins(1, 0, 0)
				pins(1, 1, 0)
				answer()
	pins(0, 0, 0)
	script.scene(4)
	return script


def add_checksums(game, files):
	for region in game["regions"].values():
		for part in region["parts"]:
			set_checksum(files[part[0]], part[1])


def get_boards(games):
	"""One game for each kind of board, and for each pair of picture chip and graphics mapper."""
	known, names = set(), []
	for name, game in games.items():
		key = (game["board"], game["change"], game["config"], game["stars"] >= 0)
		if key not in known:
			known.add(key)
			names.append(name)
	return names


def write_tests(out):
	"""The games of "mise run test:arcade": each folder has another test."""
	games = GameList().games

	def write(folder, name, script, **options):
		(out / folder).mkdir(parents=True, exist_ok=True)
		write_zip(out / folder / f"{name}.zip", make_game(games[name], script, **options))

	for name in get_boards(games):
		write("pictures", name, picture_script(games[name], 1))
		write("registers", name, register_script(games[name], 1), graphics=b"")
	for seed, name in enumerate(["ffight", "sf2"], 1):
		write("sound", name, command_script(seed), sound=random_sound(seed), samples=random_samples(seed), graphics=b"")
	for seed, name in enumerate(["dino", "wof", "punisher", "slammast"], 1):
		game = games[name]
		samples = qsound_samples(seed, game["regions"]["Samples"]["size"])
		write("qsound", name, shared_ram_script(seed), sound=qsound_program(game, seed), samples=samples, graphics=b"")
	for seed, name in enumerate(["dino", "pang3"], 1):
		write("eeprom", name, eeprom_script(games[name], seed), sound=qsound_program(games[name], seed) if name == "dino" else b"", graphics=b"")
	write("raster", "ganbare", raster_script(games["ganbare"], 1))

	#Programs that only wait, for the checks of the controls, the cheats, etc.
	waiting = Script()
	waiting.scene(0xFFFF)
	for name in ["sf2", "ffight", "captcomm", "forgottn", "mpumpkin", "willow", "1941", "dino", "ganbare"]:
		write("checks", name, waiting, sound=qsound_program(games[name], 1) if name == "dino" else random_sound(1, 1), graphics=b"")

	#Programs for the checks of the debugger (the one of the Z80 is encrypted for "dino", like the real one)
	for name in ["sf2", "dino"]:
		write("debugger", name, waiting, code="debug.bin", sound=debug_sound_program(games[name]), graphics=b"")

	#Files with the checksums of the real ones. The version for Japan only has the files that are different.
	parent, version = (make_game(games[name], waiting, sound=random_sound(1, 1), graphics=b"") for name in ("sf2", "sf2j"))
	add_checksums(games["sf2"], parent)
	add_checksums(games["sf2j"], version)
	(out / "versions").mkdir(parents=True, exist_ok=True)
	(out / "alone").mkdir(parents=True, exist_ok=True)
	known = { zlib.crc32(data) for data in parent.values() }
	own = { name: data for name, data in version.items() if zlib.crc32(data) not in known } #(The other ones often have another name)
	assert 0 < len(own) < len(version)
	write_zip(out / "versions" / "sf2.zip", parent)
	write_zip(out / "versions" / "sf2j.zip", own)
	write_zip(out / "versions" / "Street Fighter II (Japan).zip", version) #Another name: found by the checksums
	write_zip(out / "versions" / "sf2qp1.zip", dict(list(parent.items())[:3])) #Incomplete
	write_zip(out / "alone" / "sf2j.zip", own)
	write_zip(out / "alone" / "sf2.zip.txt", {})
	write_zip(out / "alone" / "other.zip", { "game.nes": bytes(40976) })


def main():
	out = pathlib.Path(sys.argv[1])
	if len(sys.argv) == 2:
		write_tests(out)
		return
	out.mkdir(parents=True, exist_ok=True)
	games = GameList().games
	for name in sys.argv[2:]:
		write_zip(out / f"{name}.zip", make_game(games[name], picture_script(games[name], 1)))


if __name__ == "__main__":
	main()
