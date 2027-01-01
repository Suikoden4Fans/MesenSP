// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria
//
//Ported from MAME (src/mame/capcom/kabuki.cpp).
#include "pch.h"
#include "Arcade/Cps1/Kabuki.h"

//Each digit of the key chooses a bit of the address (select), which decides if 2 bits change their places
uint8_t Kabuki::SwapBits(uint8_t value, uint16_t key, uint8_t select, bool reverse)
{
	for(int i = 0; i < 4; i++) {
		int bit = (key >> ((reverse ? 3 - i : i) * 4)) & 0x07;
		if(select & (1 << bit)) {
			uint8_t low = 0x01 << (i * 2);
			uint8_t high = 0x02 << (i * 2);
			value = (value & ~(low | high)) | ((value & low) << 1) | ((value & high) >> 1);
		}
	}
	return value;
}

uint8_t Kabuki::Decrypt(uint8_t value, const Keys& keys, uint16_t select)
{
	value = SwapBits(value, (uint16_t)keys.Swap1, (uint8_t)select, false);
	value = (value << 1) | (value >> 7);
	value = SwapBits(value, keys.Swap1 >> 16, (uint8_t)select, true);
	value ^= keys.Xor;
	value = (value << 1) | (value >> 7);
	value = SwapBits(value, (uint16_t)keys.Swap2, select >> 8, true);
	value = (value << 1) | (value >> 7);
	value = SwapBits(value, keys.Swap2 >> 16, select >> 8, false);
	return value;
}

vector<uint8_t> Kabuki::DecryptProgram(vector<uint8_t>& rom, ArcadeGameChange game)
{
	Keys keys;
	switch(game) {
		case ArcadeGameChange::Wof: keys = { 0x01234567, 0x54163072, 0x5151, 0x51 }; break;
		case ArcadeGameChange::Dino: keys = { 0x76543210, 0x24601357, 0x4343, 0x43 }; break;
		case ArcadeGameChange::Punisher: keys = { 0x67452103, 0x75316024, 0x2222, 0x22 }; break;
		case ArcadeGameChange::Slammast: keys = { 0x54321076, 0x65432107, 0x3131, 0x19 }; break;
		default: return rom;
	}

	//Only the first half is encrypted: the other one has the notes of the music
	vector<uint8_t> instructions(0x8000);
	for(uint32_t addr = 0; addr < 0x8000; addr++) {
		uint8_t value = rom[addr];
		instructions[addr] = Decrypt(value, keys, (uint16_t)(addr + keys.Address));
		rom[addr] = Decrypt(value, keys, (uint16_t)((addr ^ 0x1FC0) + keys.Address + 1));
	}
	return instructions;
}
