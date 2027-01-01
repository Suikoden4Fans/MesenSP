#!/usr/bin/env python3
"""Writes the list of the arcade games (Core/Arcade/Cps1/Cps1GameList.cpp) from MAME's source.

  python3 make-list.py <folder of MAME's source> Core/Arcade/Cps1/Cps1GameList.cpp

The list that is in the project comes from MAME 0.289 (git clone --depth 1 --branch mame0289 https://github.com/mamedev/mame).
"""
import json, os, re, subprocess, sys, tempfile

HEADER = """// license:BSD-3-Clause
// copyright-holders:Paul Leaman
//
//This file was made by tools/arcade-games/make-list.py from MAME's source (src/mame/capcom/cps1.cpp and cps1_v.cpp): don't change it.
//The list of the CPS1 games: their files, their boards, their controls and their switches.
#include "pch.h"
#include "Arcade/ArcadeGameList.h"
#include "Arcade/Cps1/Cps1GameConfig.h"

"""

#The same order as the enum ArcadeRegion
REGIONS = { "maincpu": "Program", "gfx": "Graphics", "audiocpu": "SoundProgram", "oki": "Samples", "qsound": "Samples", "user2": "ExtraGraphics", "timekeeper": "Clock" }
REGION_ORDER = ["Program", "Graphics", "SoundProgram", "Samples", "ExtraGraphics", "Clock"]

BOARDS = {
	"cps1_10MHz": "Cps1Slow", "cps1_12MHz": "Cps1", "forgottn": "Cps1Dials", "pang3": "Cps1Eeprom16", "wofhfh": "Cps1Eeprom8", "qsound": "Cps1QSound",
	"ganbare": "Cps1Raster", "sf2m3": "Cps1Sf2m3", "sf2cems6": "Cps1Sf2m3Slow", "sf2m10": "Cps1Sf2m10", "varthb2": "Cps1Varthb2"
}

CHANGES = {
	"empty_init": "None", "init_sf2ee": "Sf2ee", "init_sf2thndr": "Sf2thndr", "init_sf2hack": "Sf2hack", "init_sf2rk": "Sf2rk", "init_sf2rb": "Sf2rb",
	"init_sf2rb2": "Sf2rb2", "init_sf2dongb": "Sf2dongb", "init_sf2ceblp": "Sf2ceblp", "init_sf2m8": "Sf2m8", "init_wof": "Wof", "init_dino": "Dino",
	"init_punisher": "Punisher", "init_slammast": "Slammast", "init_pang3": "Pang3", "init_pang3b": "Pang3b", "init_pang3b4": "Pang3b4",
	"init_ganbare": "Ganbare", "init_dinohunt": "Dinohunt"
}

PORTS = { "IN0": "In0", "IN1": "In1", "IN2": "In2", "IN3": "In3", "DSWA": "DswA", "DSWB": "DswB", "DSWC": "DswC" }

INPUTS = {
	"IPT_JOYSTICK_RIGHT": "Right", "IPT_JOYSTICK_LEFT": "Left", "IPT_JOYSTICK_DOWN": "Down", "IPT_JOYSTICK_UP": "Up", "IPT_SELECT": "Select",
	"IPT_SERVICE1": "ServiceCoin", "SERVICE": "Test", "IPT_POSITIONAL": "Handle"
}
IGNORED_INPUTS = ("IPT_UNKNOWN", "IPT_UNUSED", "DIPUNUSED", "IPT_CUSTOM", "IPT_OUTPUT")


def text(value):
	return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


class Table:
	"""Lists of lines: a list that is already there is used again."""
	def __init__(self):
		self.lines = []
		self.known = {}

	def add(self, lines, comment=""):
		key = tuple(lines)
		if not key:
			return 0
		if key not in self.known:
			self.known[key] = len([x for x in self.lines if not x.startswith("//")])
			if comment:
				self.lines.append("//" + comment)
			self.lines.extend(key)
		return self.known[key]

	def write(self, out, declaration):
		out.append(declaration + " = {")
		out.extend("\t" + line for line in self.lines)
		out.append("};\n")


def read_files(name, steps):
	"""Returns the parts of the files for each region, and the position of the stars in the graphics."""
	regions, patch, stars, raw_sound = {}, [], -1, False
	region = None
	for step in steps:
		if step[0] == "region":
			region = step[1]
			kind = REGIONS.get(region)
			if kind:
				regions[kind] = { "size": step[2], "fill": 0xFF if step[3] & 1 else 0, "parts": [], "lastGroup": "" }
				file = None
			continue
		if region == "stars":
			assert step[0] == "copy" and step[1] == "gfx" and step[3] == 0 and step[4] == 0x8000
			stars = step[2]
			continue
		if region == "audiorom_raw":
			assert step == ["copy", "audiocpu", 0, 0, 0x8000]
			raw_sound = True
			continue
		if region == "patch":
			assert step[0] == "load"
			patch.append(step)
			continue
		if region not in REGIONS:
			continue

		parts = regions[REGIONS[region]]["parts"]
		if step[0] == "load":
			_, file, offset, size, info, group, skip, swap = step
			crc = re.search(r"crc=([0-9a-f]+);", info)
			if not crc:
				#No copy of this chip exists
				file = None
				continue
			file = { "name": file, "crc": int(crc.group(1), 16), "parts": [[0, offset, size]], "group": group, "skip": skip, "swap": swap, "position": size }
			parts.append(file)
		elif step[0] == "continue":
			if file:
				file["parts"].append([file["position"], step[1], step[2]])
				file["position"] += step[2]
		elif step[0] == "ignore":
			file["position"] += step[1]
		elif step[0] == "reload":
			#The same file again, at another place
			file["parts"].append([0, step[1], step[2]])
		elif step[0] == "copy":
			#A chip with changes, over the other program chips
			assert step[1] == "patch"
			for _, file_name, offset, size, info, group, skip, swap in patch:
				distance = group + skip
				assert offset < distance and step[2] % distance == 0 and step[4] % distance == 0
				crc = int(re.search(r"crc=([0-9a-f]+);", info).group(1), 16)
				part = [step[2] // distance * group, step[3] + offset, step[4] // distance * group]
				parts.append({ "name": file_name, "crc": crc, "parts": [part], "group": group, "skip": skip, "swap": swap, "position": size })
		elif step[0] == "fill":
			pass
		else:
			raise ValueError(f"{name}: {step}")
	return regions, stars, raw_sound


def is_active(field, ports):
	"""The condition of a switch, with the normal positions of the other ones."""
	if not field["condition"]:
		return True
	other, mask, equals, value = field["condition"].split(",")
	return ((ports[other] & int(mask)) == int(value)) == (equals == "EQUALS")


def main():
	mame, out_path = sys.argv[1], sys.argv[2]
	with tempfile.TemporaryDirectory() as temp:
		path = os.path.join(temp, "games.json")
		subprocess.run([sys.executable, "-I", os.path.join(os.path.dirname(os.path.abspath(__file__)), "extract.py"), mame, path], check=True)
		with open(path, encoding="utf-8") as f:
			data = json.load(f)

	strings = data["strings"]
	def name_of(value):
		return strings[value[1:]] if value.startswith("@") else value

	parts, regions, inputs, settings, switches, sets, chips, ranges, mappers, configs, games = (Table() for _ in range(11))
	set_index, chip_index, mapper_index = {}, {}, {}
	boards = { board["name"]: board for board in data["boards"] }
	left_out = []
	for game in data["games"]:
		name = game["name"]
		if "MACHINE_NOT_WORKING" in game["flags"]:
			left_out.append(name)
			continue

		#Files
		game_regions, stars, raw_sound = read_files(name, data["roms"][name])
		sizes = {}
		for kind, region in game_regions.items():
			for file in region["parts"]:
				sizes[file["crc"]] = max(sizes.get(file["crc"], 0), file["position"], max(p[0] + p[2] for p in file["parts"]))
		region_numbers = []
		for kind in REGION_ORDER:
			if kind not in game_regions:
				region_numbers.append("-1")
				continue
			region = game_regions[kind]
			lines = []
			for file in region["parts"]:
				for source, offset, length in file["parts"]:
					lines.append(f"{{ {text(file['name'])}, 0x{file['crc']:08X}, 0x{sizes[file['crc']]:X}, 0x{source:X}, 0x{offset:06X}, 0x{length:X}, {file['group']}, {file['skip']}, {'true' if file['swap'] else 'false'} }},")
			first = parts.add(lines, f"{name}: {kind}")
			region_numbers.append(str(regions.add([f"{{ 0x{region['size']:X}, 0x{region['fill']:02X}, {first}, {len(lines)} }},"])))

		#Controls and switches
		if game["input"] not in set_index:
			first_input, first_switch, defaults = [], [], []
			ports = { port: data["inputs"][game["input"]].get(port, []) for port in PORTS }
			normal = { port: sum(field["default"] for field in fields if not field["condition"]) for port, fields in ports.items() }
			for port, fields in ports.items():
				default = 0
				for field in fields:
					#(Some switches have another meaning in a test mode)
					if is_active(field, normal):
						default |= field["default"]
					kind = field["type"]
					if kind == "DIP":
						lines = [f"{{ 0x{value:02X}, {text(name_of(label))} }}," for value, label in field["settings"]]
						condition = "ArcadePort::None, 0, 0, true"
						if field["condition"]:
							other, mask, equals, value = field["condition"].split(",")
							assert equals in ("EQUALS", "NOTEQUALS")
							condition = f"ArcadePort::{PORTS[other]}, 0x{int(mask):02X}, 0x{int(value):02X}, {'true' if equals == 'EQUALS' else 'false'}"
						label = name_of(field["name"])
						if label not in ("Unknown", "Unused"):
							first_switch.append(f"{{ ArcadePort::{PORTS[port]}, 0x{field['mask']:02X}, 0x{field['default']:02X}, {text(label)}, {settings.add(lines)}, {len(lines)}, {condition} }},")
					elif kind not in IGNORED_INPUTS:
						match = re.fullmatch(r"IPT_(START|COIN)(\d)", kind)
						button = re.fullmatch(r"IPT_BUTTON(\d)", kind)
						if match:
							kind, player = match.group(1).capitalize(), int(match.group(2))
						elif button:
							kind, player = "Button" + button.group(1), max(field["player"], 1)
						else:
							kind, player = INPUTS[kind], max(field["player"], 1)
						first_input.append(f"{{ ArcadePort::{PORTS[port]}, ArcadeInputType::{kind}, {player - 1}, 0x{field['mask']:04X} }},")
				defaults.append(f"0x{default:04X}" if default > 0xFF else f"0x{default:02X}")
			line = f"{{ {{ {', '.join(defaults)} }}, {inputs.add(first_input, game['input'])}, {len(first_input)}, {switches.add(first_switch, game['input'])}, {len(first_switch)} }}, //{game['input']}"
			set_index[game["input"]] = len(sets.lines)
			sets.lines.append(line)

		#Picture chips
		board = boards[name]
		if board["chip"] not in chip_index:
			numbers = ", ".join
			def address(value):
				return "-1" if value < 0 else f"0x{value:02X}"
			line = f"{{ {text(board['chip'].replace('_', '-'))}, {address(board['id'][0])}, 0x{board['id'][1] & 0xFFFF:04X}, {numbers(map(address, board['multiply']))}, {address(board['layers'])}, {{ {numbers(map(address, board['priority']))} }}, {address(board['palette'])}, {{ {numbers(map(address, board['enable']))} }} }},"
			chip_index[board["chip"]] = len(chips.lines)
			chips.lines.append(line)
		if board["mapper"] not in mapper_index:
			lines = [f"{{ 0x{kind:02X}, 0x{first:05X}, 0x{last:05X}, {bank} }}," for kind, first, last, bank in board["ranges"]]
			line = f"{{ {text(board['mapper'])}, {{ {', '.join(f'0x{size:04X}' for size in board['banks'])} }}, {ranges.add(lines, board['mapper'])}, {len(lines)} }},"
			mapper_index[board["mapper"]] = len(mappers.lines)
			mappers.lines.append(line)
		config = configs.add([f"{{ {chip_index[board['chip']]}, {mapper_index[board['mapper']]}, 0x{board['in2']:02X}, 0x{board['in3']:02X}, 0x{board['changes']:02X} }},"])

		rotation = { "ROT0": 0, "ROT270": 270 }[game["rotation"]]
		games.lines.append(f"{{ {text(name)}, {text(game['parent'])}, {text(game['title'])}, {text(game['year'])}, {text(game['company'])}, ArcadeBoardType::{BOARDS[game['machine']]}, ArcadeGameChange::{CHANGES[game['init']]}, {rotation}, {set_index[game['input']]}, {config}, {stars if stars < 0 else hex(stars).upper().replace('X', 'x')}, {{ {', '.join(region_numbers)} }} }},")

	out = []
	parts.write(out, "static constexpr ArcadeRomPart _parts[]")
	regions.write(out, "static constexpr ArcadeRomRegion _regions[]")
	inputs.write(out, "static constexpr ArcadeInput _inputs[]")
	settings.write(out, "static constexpr ArcadeSwitchSetting _switchSettings[]")
	switches.write(out, "static constexpr ArcadeSwitch _switches[]")
	sets.write(out, "static constexpr ArcadeInputSet _inputSets[]")
	games.write(out, "static constexpr ArcadeGameInfo _games[]")
	out.append("const ArcadeGameTable Cps1GameConfig::GameTable = { _games, sizeof(_games) / sizeof(_games[0]), _parts, _regions, _inputs, _switchSettings, _switches, _inputSets };\n")
	chips.write(out, "const Cps1ChipB Cps1GameConfig::ChipsB[]")
	ranges.write(out, "const Cps1GraphicsRange Cps1GameConfig::GraphicsRanges[]")
	mappers.write(out, "const Cps1GraphicsMapper Cps1GameConfig::GraphicsMappers[]")
	configs.write(out, "const Cps1GameConfig Cps1GameConfig::Configs[]")
	with open(out_path, "w", encoding="utf-8") as f:
		f.write(HEADER + "// clang-format off\n" + "\n".join(out).rstrip() + "\n// clang-format on\n")
	print(f"{len(games.lines)} games, {len(parts.lines)} lines of files. Left out, because they don't work in MAME, either: {', '.join(left_out)}")


if __name__ == "__main__":
	main()
