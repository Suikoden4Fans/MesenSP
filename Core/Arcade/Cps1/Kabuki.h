// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria
//
//Ported from MAME (src/mame/capcom/kabuki.cpp).
#pragma once
#include "pch.h"
#include "Arcade/ArcadeGameList.h"

//"Kabuki": a Z80 that decrypts its program. The bits change their place, with other rules for the instructions and for the data. The
//keys were in a memory with a battery.
class Kabuki
{
private:
	struct Keys
	{
		uint32_t Swap1;
		uint32_t Swap2;
		uint16_t Address;
		uint8_t Xor;
	};

	static uint8_t SwapBits(uint8_t value, uint16_t key, uint8_t select, bool reverse);
	static uint8_t Decrypt(uint8_t value, const Keys& keys, uint16_t select);

public:
	//Decrypts the data in the ROM, and returns the instructions
	static vector<uint8_t> DecryptProgram(vector<uint8_t>& rom, ArcadeGameChange game);
};
