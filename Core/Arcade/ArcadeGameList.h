#pragma once
#include "pch.h"

//Memories that are filled with the content of the game's files
enum class ArcadeRegion : uint8_t
{
	Program, //68000
	Graphics,
	SoundProgram, //Z80
	Samples,
	ExtraGraphics,
	Clock, //Memory of the clock chip
	Count
};

//The boards, with the differences that MAME's drivers have for some games
enum class ArcadeBoardType : uint8_t
{
	Cps1, //68000 at 12 MHz
	Cps1Slow, //68000 at 10 MHz
	Cps1Dials, //Slow, and a chip for two dials (Forgotten Worlds)
	Cps1Eeprom8, //With an EEPROM (bytes)
	Cps1Eeprom16, //With an EEPROM (words) (Pang! 3)
	Cps1QSound, //With the QSound chip, and an encrypted program for the Z80
	Cps1Raster, //Slow, with interrupts for a line, and a clock chip (Ganbare! Marine Kun)
	Cps1Sf2m3, //Copies of Street Fighter II with other addresses
	Cps1Sf2m3Slow,
	Cps1Sf2m10,
	Cps1Varthb2
};

//What is different in the board or the files of one game. The names are the ones of MAME's sets.
enum class ArcadeGameChange : uint8_t
{
	None,
	Dino,
	Dinohunt,
	Ganbare,
	Pang3,
	Pang3b,
	Pang3b4,
	Punisher,
	Sf2ceblp,
	Sf2dongb,
	Sf2ee,
	Sf2hack,
	Sf2m8,
	Sf2rb,
	Sf2rb2,
	Sf2rk,
	Sf2thndr,
	Slammast,
	Wof
};

enum class ArcadePort : uint8_t
{
	In0,
	In1,
	In2,
	In3,
	DswA,
	DswB,
	DswC,
	None
};

enum class ArcadeInputType : uint8_t
{
	Up,
	Down,
	Left,
	Right,
	Button1,
	Button2,
	Button3,
	Button4,
	Button5,
	Button6,
	Start,
	Coin,
	Select,
	ServiceCoin, //A free credit
	Test, //Opens the board's test menu
	Handle //A wheel with 4 positions
};

//A part of a file, and its place in the memory
struct ArcadeRomPart
{
	const char* File;
	uint32_t Crc;
	uint32_t FileSize;
	uint32_t Source; //Position in the file
	uint32_t Offset; //Position in the memory
	uint32_t Length;
	uint8_t Group; //Number of bytes that stay together
	uint8_t Skip; //Number of bytes of the other chips after them
	bool Swap; //The bytes of a group are in the other order
};

struct ArcadeRomRegion
{
	uint32_t Size;
	uint8_t FillValue;
	uint16_t FirstPart;
	uint16_t PartCount;
};

struct ArcadeInput
{
	ArcadePort Port;
	ArcadeInputType Type;
	uint8_t Player;
	uint16_t Mask;
};

struct ArcadeSwitchSetting
{
	uint8_t Value;
	const char* Name;
};

//A setting that the owner of the machine chooses with the switches on the board
struct ArcadeSwitch
{
	ArcadePort Port;
	uint8_t Mask;
	uint8_t Default;
	const char* Name;
	uint16_t FirstSetting;
	uint8_t SettingCount;

	//Some switches have another meaning when this other switch has this value (or hasn't)
	ArcadePort ConditionPort;
	uint8_t ConditionMask;
	uint8_t ConditionValue;
	bool ConditionEquals;
};

struct ArcadeInputSet
{
	static constexpr int PortCount = (int)ArcadePort::None;

	uint16_t Defaults[PortCount];
	uint16_t FirstInput;
	uint8_t InputCount;
	uint16_t FirstSwitch;
	uint8_t SwitchCount;
};

struct ArcadeGameInfo
{
	const char* Name; //Name of the set in MAME, and of its file
	const char* Parent; //A set that has the files that this one doesn't have
	const char* Title;
	const char* Year;
	const char* Company;
	ArcadeBoardType Board;
	ArcadeGameChange Change;
	uint16_t Rotation;
	uint16_t InputSet;
	uint16_t BoardConfig; //Position in the board's own list
	int32_t StarsOffset; //Position of the stars in the graphics, or -1
	int16_t Regions[(int)ArcadeRegion::Count];
};

struct ArcadeGameTable
{
	const ArcadeGameInfo* Games;
	uint32_t GameCount;

	const ArcadeRomPart* Parts;
	const ArcadeRomRegion* Regions;
	const ArcadeInput* Inputs;
	const ArcadeSwitchSetting* SwitchSettings;
	const ArcadeSwitch* Switches;
	const ArcadeInputSet* InputSets;
};
