//What the header of a cartridge says, and the list of games. The detection of the security chip and the rules for the types of save are
//from ares (mia/medium/nintendo-64.cpp, see ../src/LICENSE).
#include <algorithm>
#include <cstring>
#include "N64Core.h"

namespace
{
	enum : uint8_t
	{
		ControllerPak = 1,
		RumblePak = 2,
		Clock = 4,
		FlashMx = 8
	};

	struct GameEntry
	{
		const char* Code;
		N64SaveType SaveType;
		uint8_t Flags;
	};

	const GameEntry gameList[] = {
#include "N64GameList.inc"
	};

	constexpr uint32_t BootCodeStart = 0x40;
	constexpr uint32_t BootCodeEnd = 0x1000;
	constexpr uint32_t MaxRomSize = 0x04000000; //64 MB

	uint32_t Read32(const uint8_t* data)
	{
		return ((uint32_t)data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
	}

	uint32_t RotateLeft(uint32_t value, uint32_t shift)
	{
		return (value << (shift & 31)) | (value >> ((32 - shift) & 31));
	}

	uint32_t RotateRight(uint32_t value, uint32_t shift)
	{
		return RotateLeft(value, 32 - (shift & 31));
	}

	uint32_t Mix(uint32_t a, uint32_t b, uint32_t c)
	{
		uint64_t product = (uint64_t)a * (b == 0 ? c : b);
		uint32_t difference = (uint32_t)(product >> 32) - (uint32_t)product;
		return difference ? difference : a;
	}

	//The console calculates this from the first program of the cartridge, and compares it with the value of the security chip
	uint64_t GetBootChecksum(uint8_t seed, const uint8_t* code)
	{
		constexpr uint32_t multiplier = 0x6c078965;
		uint32_t data = Read32(code);
		uint32_t state[16];
		std::fill_n(state, 16, (multiplier * seed + 1) ^ data);

		uint32_t next = data;
		uint32_t last;
		for(uint32_t i = 1;; i++) {
			last = data;
			data = next;

			state[0] += Mix(1007 - i, data, i);
			state[1] = Mix(state[1], data, i);
			state[2] ^= data;
			state[3] += Mix(data + 5, multiplier, i);
			state[9] = last < data ? Mix(state[9], data, i) : state[9] + data;
			state[4] += RotateRight(data, last & 0x1F);
			state[7] = Mix(state[7], RotateLeft(data, last & 0x1F), i);
			state[6] = data < state[6] ? (state[3] + state[6]) ^ (data + i) : (state[4] + data) ^ state[6];
			state[5] += RotateLeft(data, last >> 27);
			state[8] = Mix(state[8], RotateRight(data, last >> 27), i);
			if(i == 1008) {
				break;
			}

			next = Read32(code + i * 4);
			state[15] = Mix(Mix(state[15], RotateLeft(data, last >> 27), i), RotateLeft(next, data >> 27), i);
			state[14] = Mix(Mix(state[14], RotateRight(data, last & 0x1F), i), RotateRight(next, data & 0x1F), i);
			state[13] += RotateRight(data, data & 0x1F) + RotateRight(next, next & 0x1F);
			state[10] = Mix(state[10] + data, next, i);
			state[11] = Mix(state[11] ^ data, next, i);
			state[12] += state[8] ^ data;
		}

		uint32_t result[4];
		std::fill_n(result, 4, state[0]);
		for(uint32_t i = 0; i < 16; i++) {
			data = state[i];
			result[0] += RotateRight(data, data & 0x1F);
			result[1] = data < result[0] ? result[1] + data : Mix(result[1], data, i);
			result[2] = ((data & 0x02) >> 1) == (data & 0x01) ? result[2] + data : Mix(result[2], data, i);
			result[3] = (data & 0x01) ? result[3] ^ data : Mix(result[3], data, i);
		}
		return (((uint64_t)Mix(result[0], result[1], 16) << 32) | (result[3] ^ result[2])) & 0xFFFFFFFFFFFF;
	}

	//Returns an empty text when it's unknown
	std::string GetSecurityChip(const uint8_t* rom)
	{
		static constexpr struct
		{
			uint8_t Seed;
			uint64_t Checksum;
			const char* Name;
		} chips[] = {
			{ 0x3F, 0xa536c0f1d859, "CIC-NUS-6102" },
			{ 0x3F, 0x45cc73ee317a, "CIC-NUS-6101" },
			{ 0x3F, 0x44160ec5d9af, "CIC-NUS-7102" },
			{ 0x78, 0x586fd4709867, "CIC-NUS-6103" },
			{ 0x91, 0x8618a45bc2d3, "CIC-NUS-6105" },
			{ 0x85, 0x2bbad4e6eb74, "CIC-NUS-6106" },
			{ 0xAC, 0x93e983a8f152, "CIC-NUS-5101" },
			{ 0xDD, 0x32b294e2ab90, "CIC-NUS-8303" },
			{ 0xDD, 0x6ee8d9e84970, "CIC-NUS-8401" },
			{ 0xDD, 0x083c6c77e0b1, "CIC-NUS-5167" },
			{ 0xDE, 0x05ba2ef0a5f1, "CIC-NUS-DDUS" },
		};

		int seed = -1;
		uint64_t checksum = 0;
		for(auto& chip : chips) {
			if(chip.Seed != seed) {
				seed = chip.Seed;
				checksum = GetBootChecksum(chip.Seed, rom + BootCodeStart);
			}
			if(checksum == chip.Checksum) {
				return chip.Name;
			}
		}
		return "";
	}

	void SwapBytes(std::vector<uint8_t>& data, uint32_t count)
	{
		for(size_t i = 0; i + count <= data.size(); i += count) {
			std::reverse(data.begin() + i, data.begin() + i + count);
		}
	}

	//The name can have Japanese characters (Shift JIS): only the others can be shown
	std::string GetTitle(const uint8_t* text)
	{
		std::string title;
		for(int i = 0; i < 20; i++) {
			if(text[i] >= 0x20 && text[i] < 0x7F) {
				title += (char)text[i];
			}
		}
		size_t end = title.find_last_not_of(' ');
		return end == std::string::npos ? "" : title.substr(0, end + 1);
	}
}

bool N64Core::ConvertRom(std::vector<uint8_t>& rom)
{
	if(rom.size() < BootCodeEnd || rom.size() > MaxRomSize) {
		return false;
	}

	//The first byte of a cartridge is always the same: it says how the console must read the cartridge
	static constexpr uint8_t firstByte = 0x80;
	if(rom[0] == firstByte) {
		//.z64: the order of the console
	} else if(rom[1] == firstByte) {
		SwapBytes(rom, 2); //.v64
	} else if(rom[3] == firstByte) {
		SwapBytes(rom, 4); //.n64
	} else {
		return false;
	}
	rom.resize((rom.size() + 7) & ~(size_t)7);
	return true;
}

N64RomInfo N64Core::ReadRomInfo(const std::vector<uint8_t>& rom)
{
	N64RomInfo info;
	const uint8_t* header = rom.data();
	info.EntryPoint = Read32(header + 8);
	info.Title = GetTitle(header + 0x20);
	info.Revision = header[0x3F];

	const char country = (char)header[0x3E];
	const std::string code((const char*)header + 0x3B, 3);
	if(std::all_of(header + 0x3B, header + 0x3F, [](uint8_t c) { return c >= 0x20 && c < 0x7F; })) {
		info.GameCode = code + country;
	}
	info.IsPal = country != 0 && strchr("DFHILPSUWXYZ", country) != nullptr;
	info.IsRegionFree = country == 0;

	info.SecurityChip = GetSecurityChip(header);
	if(info.SecurityChip.empty()) {
		info.SecurityChip = "CIC-NUS-6102";
	}
	if(info.IsPal) {
		//The same chips have other names in the cartridges for PAL consoles
		static constexpr const char* names[][2] = { { "CIC-NUS-6102", "CIC-NUS-7101" }, { "CIC-NUS-6103", "CIC-NUS-7103" }, { "CIC-NUS-6105", "CIC-NUS-7105" }, { "CIC-NUS-6106", "CIC-NUS-7106" } };
		for(auto& name : names) {
			if(info.SecurityChip == name[0]) {
				info.SecurityChip = name[1];
				break;
			}
		}
	}

	auto set = [&](N64SaveType saveType, uint8_t flags) {
		info.IsKnownGame = true;
		info.SaveType = saveType;
		info.UsesControllerPak = (flags & ControllerPak) != 0;
		info.UsesRumblePak = (flags & RumblePak) != 0;
		info.HasClock = (flags & Clock) != 0;
		if(saveType == N64SaveType::FlashRam) {
			info.FlashModel = (flags & FlashMx) ? "MX29L1100" : "Unknown";
		}
	};

	for(const GameEntry& game : gameList) {
		if(code == game.Code) {
			set(game.SaveType, game.Flags);
		}
	}

	//The same game can have another type of save in another country
	const bool isJapan = country == 'J';
	if(code == "N3H") {
		set(isJapan ? N64SaveType::Sram : N64SaveType::None, isJapan ? RumblePak : ControllerPak | RumblePak);
	} else if(code == "ND3" || code == "ND4") {
		set(isJapan ? N64SaveType::Eeprom16K : N64SaveType::None, isJapan ? RumblePak : ControllerPak);
	} else if(code == "NSM") {
		set(N64SaveType::Eeprom4K, isJapan && info.Revision == 3 ? RumblePak : 0);
	} else if(code == "NWR") {
		set(N64SaveType::Eeprom4K, ControllerPak | (isJapan && info.Revision == 2 ? RumblePak : 0));
	} else if(code == "NK4") {
		set(isJapan && info.Revision < 2 ? N64SaveType::Sram : N64SaveType::Eeprom16K, RumblePak);
	} else if(code == "NDK") {
		set(isJapan ? N64SaveType::Eeprom4K : N64SaveType::None, 0);
	} else if(code == "NWT") {
		set(isJapan ? N64SaveType::Eeprom4K : N64SaveType::None, isJapan ? 0 : ControllerPak);
	} else if(code[1] == 'E' && code[2] == 'D') {
		//Homebrew: the header says what it uses (the format of libdragon and EverDrive)
		static constexpr N64SaveType types[] = { N64SaveType::None, N64SaveType::Eeprom4K, N64SaveType::Eeprom16K, N64SaveType::Sram, N64SaveType::Sram96K, N64SaveType::FlashRam, N64SaveType::Sram128K };
		const uint8_t type = info.Revision >> 4;
		bool usesControllerPak = false;
		for(int i = 0; i < 4; i++) {
			usesControllerPak |= header[0x34 + i] == 0x02;
		}
		set(type < sizeof(types) / sizeof(types[0]) ? types[type] : N64SaveType::None, (uint8_t)((usesControllerPak ? ControllerPak : RumblePak) | ((info.Revision & 0x01) ? Clock : 0)));
		info.IsRegionFree = (info.Revision & 0x02) != 0;
		info.Revision = 0;
	}
	return info;
}
