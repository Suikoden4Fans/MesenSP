#pragma once
#include "pch.h"
#include "Arcade/ArcadeGameList.h"

//The CPS-B chip: each version has its registers at other addresses, to make copies difficult. -1: the chip doesn't have it.
struct Cps1ChipB
{
	const char* Name;
	int8_t IdAddress;
	uint16_t IdValue;

	//Multiplication: the games check it
	int8_t Factor1;
	int8_t Factor2;
	int8_t ResultLow;
	int8_t ResultHigh;

	int8_t LayerControl;
	int8_t Priorities[4];
	int8_t PaletteControl;
	uint16_t LayerMasks[5]; //Bits of LayerControl that enable the 3 layers and the 2 layers of stars
};

enum Cps1GraphicsType : uint8_t
{
	Sprites = 0x01,
	Layer1 = 0x02,
	Layer2 = 0x04,
	Layer3 = 0x08,
	Stars = 0x10
};

//Numbers of the tiles (8x8 pixels) that a bank of the graphics ROM contains
struct Cps1GraphicsRange
{
	uint8_t Types; //See Cps1GraphicsType
	uint32_t First;
	uint32_t Last;
	uint8_t Bank;
};

//The chip (PAL) that chooses the ROM for each tile
struct Cps1GraphicsMapper
{
	const char* Name;
	uint32_t BankSizes[4];
	uint16_t FirstRange;
	uint8_t RangeCount;
};

struct Cps1GameConfig
{
	uint8_t ChipB;
	uint8_t Mapper;
	uint8_t In2Address; //Registers of the CPS-B chip for more buttons and players
	uint8_t In3Address;
	uint8_t Changes; //What is different in the picture of some copies (see Cps1Video)

	static const ArcadeGameTable GameTable;
	static const Cps1ChipB ChipsB[];
	static const Cps1GraphicsRange GraphicsRanges[];
	static const Cps1GraphicsMapper GraphicsMappers[];
	static const Cps1GameConfig Configs[];
};
