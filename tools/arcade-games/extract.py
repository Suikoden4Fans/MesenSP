#!/usr/bin/env python3
"""Reads the list of games (files, inputs, DIP switches) from MAME's source, for make-list.py.

  python3 extract.py <folder of MAME's source> <output .json>

MAME's drivers describe the games with macros. This compiles the part of the driver with the descriptions, with other macros that
print them. Needs a C++ compiler (CXX, default: c++).
"""
import json, os, re, subprocess, sys, tempfile

MACROS = r"""
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>
using std::string;

static string quote(const string& s)
{
	string out = "\"";
	for(char c : s) {
		if(c == '"' || c == '\\') {
			out += '\\';
		}
		out += c;
	}
	return out + "\"";
}

/* ---- Files ---- */

static int romCount = 0;
struct Rom
{
	bool first = true;
	void Line(string text) { printf("%s\n\t\t%s", first ? "" : ",", text.c_str()); first = false; }
	void Region(uint32_t size, const char* tag, int flags) { Line("[\"region\", " + quote(tag) + ", " + std::to_string(size) + ", " + std::to_string(flags) + "]"); }
	void Load(const char* name, uint32_t offset, uint32_t size, const char* hash, int group, int skip, int reverse)
	{
		Line("[\"load\", " + quote(name) + ", " + std::to_string(offset) + ", " + std::to_string(size) + ", " + quote(hash) + ", " + std::to_string(group) + ", " + std::to_string(skip) + ", " + std::to_string(reverse) + "]");
	}
	void Simple(const char* type, uint32_t a, uint32_t b, uint32_t c = 0) { Line("[" + quote(type) + ", " + std::to_string(a) + ", " + std::to_string(b) + ", " + std::to_string(c) + "]"); }
	void Copy(const char* tag, uint32_t from, uint32_t to, uint32_t size) { Line("[\"copy\", " + quote(tag) + ", " + std::to_string(from) + ", " + std::to_string(to) + ", " + std::to_string(size) + "]"); }
};

#define CRC(x) "crc=" #x ";"
#define SHA1(x) ""
#define BAD_DUMP "bad;"
#define NO_DUMP "nodump;"
#define ROMREGION_ERASEFF 1
#define ROMREGION_ERASE00 2
#define ROMREGION_ERASE 2
#define ROM_START(name) static void rom_##name(Rom& r) {
#define ROM_END }
#define ROM_REGION(size, tag, flags) r.Region(size, tag, flags);
#define ROM_LOAD(name, offset, size, hash) r.Load(name, offset, size, hash, 1, 0, 0);
#define ROM_LOAD_OPTIONAL(name, offset, size, hash) r.Load(name, offset, size, hash, 1, 0, 0);
#define ROM_LOAD16_BYTE(name, offset, size, hash) r.Load(name, offset, size, hash, 1, 1, 0);
#define ROM_LOAD16_WORD(name, offset, size, hash) r.Load(name, offset, size, hash, 1, 0, 0);
#define ROM_LOAD16_WORD_SWAP(name, offset, size, hash) r.Load(name, offset, size, hash, 2, 0, 1);
#define ROM_LOAD32_BYTE(name, offset, size, hash) r.Load(name, offset, size, hash, 1, 3, 0);
#define ROM_LOAD32_WORD(name, offset, size, hash) r.Load(name, offset, size, hash, 2, 2, 0);
#define ROM_LOAD32_WORD_SWAP(name, offset, size, hash) r.Load(name, offset, size, hash, 2, 2, 1);
#define ROM_LOAD64_BYTE(name, offset, size, hash) r.Load(name, offset, size, hash, 1, 7, 0);
#define ROM_LOAD64_WORD(name, offset, size, hash) r.Load(name, offset, size, hash, 2, 6, 0);
#define ROM_CONTINUE(offset, size) r.Simple("continue", offset, size);
#define ROM_RELOAD(offset, size) r.Simple("reload", offset, size);
#define ROM_IGNORE(size) r.Simple("ignore", size, 0);
#define ROM_FILL(offset, size, value) r.Simple("fill", offset, size, value);
#define ROM_COPY(tag, from, to, size) r.Copy(tag, from, to, size);

/* ---- Inputs ---- */

typedef uint32_t ioport_value;
struct Setting { uint32_t Value; string Name; };
struct Field
{
	uint32_t Mask, Default;
	string Type, Name;
	int Player = 0;
	string Condition;
	std::vector<Setting> Settings;
};

struct Input
{
	std::map<string, std::vector<Field>> Ports;
	std::vector<string> Order;
	string Port;
	Field* Last = nullptr;

	void Start(const char* tag) { Port = tag; Ports[Port].clear(); Order.push_back(tag); }
	void Modify(const char* tag) { Port = tag; }
	void Add(uint32_t mask, uint32_t value, string type, string name)
	{
		Field field = { mask, value, type, name };
		std::vector<Field>& fields = Ports[Port];
		fields.push_back(field);
		Last = &fields.back();
	}
	//A new field replaces the ones before that have one of its bits, unless they depend on other positions of the switches (the same rules
	//as in MAME's ioport.cpp)
	void Finish()
	{
		for(auto& port : Ports) {
			std::vector<Field> out;
			for(Field& field : port.second) {
				std::vector<Field> kept;
				for(Field& old : out) {
					if(!(old.Mask & field.Mask) || (!field.Condition.empty() && !old.Condition.empty() && field.Condition != old.Condition)) {
						kept.push_back(old);
					} else if((old.Type == "IPT_UNUSED" || old.Type == "IPT_UNKNOWN") && (old.Mask & ~field.Mask)) {
						old.Mask &= ~field.Mask;
						kept.push_back(old);
					}
				}
				out = kept;
				out.push_back(field);
			}
			port.second = out;
		}
		Last = nullptr;
	}
};

enum { IP_ACTIVE_LOW = -1, IP_ACTIVE_HIGH = 0 };
#define INPUT_PORTS_START(name) void input_##name(Input& i) {
#define INPUT_PORTS_END i.Finish(); }
#define PORT_START(tag) i.Start(tag);
#define PORT_MODIFY(tag) i.Modify(tag);
#define PORT_INCLUDE(name) input_##name(i);
#define PORT_BIT(mask, value, type) i.Add(mask, value, #type, "");
#define PORT_PLAYER(n) i.Last->Player = n;
#define PORT_NAME(x) i.Last->Name = x;
#define PORT_DIPNAME(mask, value, name) i.Add(mask, value, "DIP", name);
#define PORT_DIPSETTING(value, name) i.Last->Settings.push_back({ value, name });
#define PORT_DIPLOCATION(x)
#define PORT_DIPUNUSED_DIPLOC(mask, value, loc) i.Add(mask, value, "DIPUNUSED", "");
#define PORT_DIPUNKNOWN_DIPLOC(mask, value, loc) i.Add(mask, value, "DIPUNUSED", "");
#define PORT_DIPUNUSED(mask, value) i.Add(mask, value, "DIPUNUSED", "");
#define PORT_DIPUNKNOWN(mask, value) i.Add(mask, value, "DIPUNUSED", "");
#define PORT_SERVICE(mask, value) i.Add(mask, (value) ? (mask) : 0, "SERVICE", "");
#define PORT_SERVICE_NO_TOGGLE(mask, value) i.Add(mask, (value) ? (mask) : 0, "SERVICE", "");
#define PORT_SERVICE_DIPLOC(mask, value, loc) i.Add(mask, (value) ? (mask) : 0, "DIP", "Test"); i.Last->Settings.push_back({ (uint32_t)(mask), "Off" }); i.Last->Settings.push_back({ 0, "On" });
#define PORT_CONDITION(tag, mask, condition, value) i.Last->Condition = string(tag) + "," + std::to_string(mask) + "," #condition "," + std::to_string(value);
#define DEF_STR(x) "@" #x
#define PORT_8WAY
#define PORT_4WAY
#define PORT_2WAY
#define PORT_COCKTAIL
#define PORT_IMPULSE(x)
#define PORT_CODE(x)
#define PORT_CODE_INC(x)
#define PORT_CODE_DEC(x)
#define PORT_SENSITIVITY(x)
#define PORT_KEYDELTA(x)
#define PORT_CENTERDELTA(x)
#define PORT_POSITIONS(x)
#define PORT_REMAP_TABLE(x)
#define PORT_WRAPS
#define PORT_REVERSE
#define PORT_MINMAX(a, b)
#define PORT_RESET
#define PORT_FULL_TURN_COUNT(x)
#define PORT_TOGGLE
#define PORT_READ_LINE_DEVICE_MEMBER(...)
#define PORT_WRITE_LINE_DEVICE_MEMBER(...)
#define PORT_READ_LINE_MEMBER(...)
#define PORT_CUSTOM_MEMBER(...)
#define INPUT_PORTS_EXTERN(name)
"""

MAIN = r"""
template<typename T> static void Separate(bool& first, T print) { if(!first) { printf(","); } first = false; print(); }

int main()
{
	printf("{\n\"roms\": {");
	bool first = true;
#define ROM_SET(name) Separate(first, [&]() { printf("\n\t\"" #name "\": ["); Rom r; rom_##name(r); printf("]"); });
@ROMS@
	printf("},\n\"inputs\": {");
	first = true;
#define INPUT_SET(name) Separate(first, [&]() { \
		Input i; input_##name(i); \
		printf("\n\t\"" #name "\": {"); \
		bool firstPort = true; \
		for(auto& port : i.Ports) { \
			Separate(firstPort, [&]() { \
				printf("\n\t\t%s: [", quote(port.first).c_str()); \
				bool firstField = true; \
				for(Field& f : port.second) { \
					Separate(firstField, [&]() { \
						printf("\n\t\t\t{\"mask\": %u, \"default\": %u, \"type\": %s, \"name\": %s, \"player\": %d, \"condition\": %s, \"settings\": [", f.Mask, f.Default & f.Mask, quote(f.Type).c_str(), quote(f.Name).c_str(), f.Player, quote(f.Condition).c_str()); \
						bool firstSetting = true; \
						for(Setting& s : f.Settings) { Separate(firstSetting, [&]() { printf("[%u, %s]", s.Value, quote(s.Name).c_str()); }); } \
						printf("]}"); \
					}); \
				} \
				printf("]"); \
			}); \
		} \
		printf("}"); \
	});
@INPUTS@
	printf("}\n}\n");
}
"""


PICTURE_MACROS = r"""
#include <cstdio>
struct gfx_range { int type = 0; int start = 0; int end = 0; int bank = 0; };
struct CPS1config
{
	const char* name = nullptr;
	int cpsb_addr = 0, cpsb_value = 0, mult_factor1 = 0, mult_factor2 = 0, mult_result_lo = 0, mult_result_hi = 0;
	int unknown1 = 0, unknown2 = 0, unknown3 = 0, layer_control = 0;
	int priority[4] {};
	int palette_control = 0;
	int layer_enable_mask[5] {};
	int bank_sizes[4] {};
	const gfx_range* bank_mapper;
	int in2_addr = 0, in3_addr = 0, out2_addr = 0, bootleg_kludge = 0;
};
"""

PICTURE_MAIN = r"""
int main()
{
	printf("{\"boards\": [");
	for(const CPS1config* c = cps1_config_table; c->name; c++) {
		printf("%s\n\t{\"name\": \"%s\", \"id\": [%d, %d], \"multiply\": [%d, %d, %d, %d], \"layers\": %d, \"priority\": [%d, %d, %d, %d], \"palette\": %d, \"enable\": [%d, %d, %d, %d, %d], ",
			c == cps1_config_table ? "" : ",", c->name, c->cpsb_addr, c->cpsb_value, c->mult_factor1, c->mult_factor2, c->mult_result_lo, c->mult_result_hi, c->layer_control,
			c->priority[0], c->priority[1], c->priority[2], c->priority[3], c->palette_control,
			c->layer_enable_mask[0], c->layer_enable_mask[1], c->layer_enable_mask[2], c->layer_enable_mask[3], c->layer_enable_mask[4]);
		printf("\"banks\": [%d, %d, %d, %d], \"ranges\": [", c->bank_sizes[0], c->bank_sizes[1], c->bank_sizes[2], c->bank_sizes[3]);
		for(const gfx_range* r = c->bank_mapper; r && r->type; r++) {
			printf("%s[%d, %d, %d, %d]", r == c->bank_mapper ? "" : ", ", r->type, r->start, r->end, r->bank);
		}
		printf("], \"in2\": %d, \"in3\": %d, \"out2\": %d, \"changes\": %d}", c->in2_addr, c->in3_addr, c->out2_addr, c->bootleg_kludge);
	}
	printf("]}\n");
}
"""


def run(source):
	"""Compiles and runs a program, and reads the JSON that it prints."""
	with tempfile.TemporaryDirectory() as temp:
		path = os.path.join(temp, "games.cpp")
		with open(path, "w", encoding="utf-8") as f:
			f.write(source)
		subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-w", "-O0", path, "-o", path + ".out"], check=True)
		return json.loads(subprocess.run([path + ".out"], check=True, capture_output=True, text=True).stdout)


def read_picture_tables(mame):
	"""The CPS-B chip and the chip that finds the graphics in the ROMs, for each game."""
	with open(os.path.join(mame, "src/mame/capcom/cps1_v.cpp"), encoding="utf-8") as f:
		source = f.read()
	start = source.index("static constexpr unsigned GFXTYPE_SPRITES")
	end = source.index("};", source.index("cps1_config_table[]")) + 2
	#Names of the PALs and of the CPS-B versions, for the comments
	table = source[source.index("cps1_config_table[]"):end]
	names = {name: (board, mapper) for name, board, mapper in re.findall(r'\{\s*"(\w+)",\s*(\w+),\s*mapper_(\w+)', table)}
	data = run(PICTURE_MACROS + source[start:end] + PICTURE_MAIN)
	for board in data["boards"]:
		board["chip"], board["mapper"] = names[board["name"]]
	return data


def main():
	mame, out = sys.argv[1], sys.argv[2]
	with open(os.path.join(mame, "src/mame/capcom/cps1.cpp"), encoding="utf-8") as f:
		source = f.read()
	lines = source.split("\n")

	#The inputs: from the first macro for the coins to the last list. The files: between them and the games.
	first_input = next(i for i, line in enumerate(lines) if "#define CPS1_COINAGE_1" in line)
	input_ends = [i for i, line in enumerate(lines) if line.startswith("INPUT_PORTS_END")]
	first_rom = next(i for i, line in enumerate(lines) if line.startswith("#define CODE_SIZE") or line.startswith("ROM_START"))
	rom_ends = [i for i, line in enumerate(lines) if line.startswith("ROM_END")]
	inputs = "\n".join(lines[first_input:input_ends[-1] + 1])
	roms = "\n".join(lines[first_rom:rom_ends[-1] + 1])

	text = MACROS + inputs + "\n" + roms + "\n" + MAIN
	text = text.replace("@ROMS@", "\n".join(f"\tROM_SET({name})" for name in re.findall(r"^ROM_START\( *(\w+) *\)", roms, re.M)))
	text = text.replace("@INPUTS@", "\n".join(f"\tINPUT_SET({name})" for name in re.findall(r"^(?:static )?INPUT_PORTS_START\( *(\w+) *\)", inputs, re.M)))

	data = run(text)

	games = []
	for kind, arguments in re.findall(r"^(GAME|GAMEL|CONS)\((.*?)\)\s*(?://.*|/\*.*)?$", source, re.M):
		fields = [x.strip() for x in re.findall(r'(?:"(?:[^"\\]|\\.)*"|[^,"])+', arguments)]
		if kind == "CONS":
			year, name, parent, _, machine, input, cls, init, company, title, flags = fields[:11]
			rotation = "ROT0"
		else:
			year, name, parent, machine, input, cls, init, rotation, company, title, flags = fields[:11]
		games.append({
			"name": name, "parent": "" if parent == "0" else parent, "year": year, "machine": machine, "input": input,
			"init": init, "rotation": rotation, "company": company.strip('"'), "title": title.strip('"').replace('\\"', '"'), "flags": flags
		})
	data["games"] = games

	#The texts of DEF_STR
	with open(os.path.join(mame, "src/emu/ioport.h"), encoding="utf-8") as f:
		ioport = f.read()
	with open(os.path.join(mame, "src/emu/ioport.cpp"), encoding="utf-8") as f:
		ioport += f.read()
	data["strings"] = dict(re.findall(r'\{ INPUT_STRING_(\w+), "([^"]*)" \}', ioport))

	data.update(read_picture_tables(mame))

	with open(out, "w", encoding="utf-8") as f:
		json.dump(data, f)
	print(f"{len(games)} games, {len(data['roms'])} lists of files, {len(data['inputs'])} lists of inputs, {len(data['strings'])} texts")


if __name__ == "__main__":
	main()
