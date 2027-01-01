#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//The only door between MesenSP and ares' Nintendo 64 engine (../src). Its headers aren't used here.

enum class N64MemoryId : uint8_t
{
	None,
	WorkRam, //RDRAM: 4 or 8 MB
	RspDmem, //4 KB: data of the RSP
	RspImem, //4 KB: code of the RSP
	PrgRom,
	SaveRam, //EEPROM, SRAM or FlashRAM
	ControllerPak1, //32 KB
	ControllerPak2,
	ControllerPak3,
	ControllerPak4,
	PifRam, //64 bytes: messages for the controllers
	Count
};

enum class N64Region : uint8_t
{
	Auto, //The one of the game
	Ntsc,
	Pal
};

enum class N64SaveType : uint8_t
{
	Auto, //From the list of games
	None,
	Eeprom4K, //512 bytes
	Eeprom16K, //2 KB
	Sram, //32 KB
	Sram96K,
	Sram128K,
	FlashRam //128 KB
};

enum class N64DeviceType : uint8_t
{
	None,
	Controller,
	Mouse
};

//What is plugged in the controller
enum class N64PakType : uint8_t
{
	None,
	ControllerPak, //Memory card
	RumblePak
};

struct N64RomInfo
{
	std::string Title; //Name in the cartridge's header
	std::string GameCode; //NSME
	uint8_t Revision = 0;
	bool IsPal = false;
	bool IsRegionFree = false;
	std::string SecurityChip; //CIC-NUS-6102
	uint32_t EntryPoint = 0; //First instruction of the game

	//From the list of games, or the header of homebrew
	bool IsKnownGame = false;
	N64SaveType SaveType = N64SaveType::None;
	std::string FlashModel;
	bool UsesControllerPak = false;
	bool UsesRumblePak = false;
	bool HasClock = false;
};

struct N64Settings
{
	std::vector<uint8_t> Rom; //See N64Core::ConvertRom
	N64Region Region = N64Region::Auto;
	N64SaveType SaveType = N64SaveType::Auto;
	bool ExpansionPak = true; //8 MB instead of 4
};

//Changes to these don't need a new start
struct N64VideoSettings
{
	uint8_t Scale = 1; //1, 2, 4 or 8: the 3D graphics are drawn with a higher resolution
	bool Supersampling = false; //Then the picture has the console's resolution
	bool VideoInterfaceFilters = true; //The console's own smoothing of the picture
	bool WeaveDeinterlacing = false; //Both halves of an interlaced picture together

	bool operator==(const N64VideoSettings& other) const
	{
		return Scale == other.Scale && Supersampling == other.Supersampling && VideoInterfaceFilters == other.VideoInterfaceFilters && WeaveDeinterlacing == other.WeaveDeinterlacing;
	}
};

//Buttons of the controller and of the mouse (1 = pressed), in the console's order
namespace N64Buttons
{
	enum N64Buttons : uint16_t
	{
		CRight = 1 << 0,
		CLeft = 1 << 1,
		CDown = 1 << 2,
		CUp = 1 << 3,
		R = 1 << 4,
		L = 1 << 5,
		Right = 1 << 8,
		Left = 1 << 9,
		Down = 1 << 10,
		Up = 1 << 11,
		Start = 1 << 12,
		Z = 1 << 13,
		B = 1 << 14,
		A = 1 << 15,

		MouseRight = B,
		MouseLeft = A
	};
}

struct N64DeviceInput
{
	N64DeviceType Type = N64DeviceType::None;
	N64PakType Pak = N64PakType::None;
	uint16_t Buttons = 0;

	//Stick: about -85 to 85, positive: right, up. Mouse: movement.
	int8_t X = 0;
	int8_t Y = 0;
};

struct N64Input
{
	static constexpr int DeviceCount = 4;
	N64DeviceInput Devices[DeviceCount];
};

struct N64AudioBlock
{
	const int16_t* Samples;
	uint32_t Count; //pairs of samples
	uint32_t Rate; //The games select it
};

struct N64Frame
{
	const uint32_t* Pixels = nullptr; //$00RRGGBB
	uint32_t Width = 0; //640 * scale. 0: the picture hasn't changed
	uint32_t Height = 0; //240 * scale, 480 when it's interlaced (PAL: 288 and 576)
	uint32_t Pitch = 0; //in pixels

	std::vector<N64AudioBlock> Audio;
	bool Rumble[N64Input::DeviceCount] = {};
};

struct N64Registers
{
	uint64_t R[32] = {};
	uint64_t HI = 0;
	uint64_t LO = 0;
	uint64_t PC = 0; //Address of the next instruction
	uint64_t NextPC = 0; //Address of the one after it
	uint32_t PhysicalPC = 0; //$FFFFFFFF: the virtual memory has nothing at this address
	uint32_t OpCode = 0; //Next instruction
	bool IsDelaySlot = false; //The next instruction is in the delay slot of a jump

	uint64_t Cop0[32] = {};

	//Coprocessor 1 (calculations with fractions)
	uint64_t F[32] = {};
	uint32_t FpuControl = 0;

	bool LoadLinked = false; //LL and SC
};

struct N64RspRegisters
{
	uint32_t R[32] = {};
	uint16_t PC = 0; //Address of the next instruction: $1000 to $1FFC
	uint32_t OpCode = 0;
	bool IsDelaySlot = false;
	bool Halted = true;

	uint16_t V[32][8] = {};
	uint16_t Accumulator[3][8] = {}; //Upper, middle and lower part
	uint16_t VCO = 0;
	uint16_t VCC = 0;
	uint8_t VCE = 0;

	uint32_t Status = 0;
	uint32_t DmaMemoryAddress = 0; //In the RSP's memory
	uint32_t DmaRamAddress = 0;
};

//A game runs the same instructions again and again. The debugger sees each one once, and all the ones that it asks for.
namespace N64InstructionNeeds
{
	enum N64InstructionNeeds : uint8_t
	{
		SeeAgain = 1, //This instruction, each time that it runs
		SeeNext = 2 //The next instructions, until it says something else
	};
}

//What the engine calls
class IN64CoreHost
{
public:
	virtual ~IN64CoreHost() = default;

	//The memories aren't at the same place anymore
	virtual void ProcessMemoryMoved() = 0;
	virtual void ProcessLogMessage(bool isError, const char* message) = 0;

	//Debugger (see SetHooks). The addresses are physical ones: $00000000 to $1FFFFFFF.
	//Returns what the debugger needs next (N64InstructionNeeds)
	virtual uint8_t ProcessInstruction(uint32_t address, uint32_t opCode) = 0;
	//All the exceptions. isInterrupt: false for the others (system calls, virtual memory...)
	virtual void ProcessInterrupt(uint32_t returnAddress, uint32_t address, bool isInterrupt) = 0;
	//isDma: copies between the cartridge, the RAM and the RSP's memories
	virtual void ProcessRead(uint32_t address, uint32_t& value, uint8_t size, bool isDma) = 0;
	virtual void ProcessWrite(uint32_t address, uint32_t& value, uint8_t size, bool isDma) = 0;

	//The RSP's program: $000 to $FFF is its data memory, $1000 to $1FFF its instruction memory
	virtual uint8_t ProcessRspInstruction(uint32_t address, uint32_t opCode) = 0;
	virtual void ProcessRspRead(uint32_t address, uint32_t value, uint8_t size, bool isDma) = 0;
	virtual void ProcessRspWrite(uint32_t address, uint32_t value, uint8_t size, bool isDma) = 0;
};

//A Nintendo 64. The engine only has one console, but MesenSP needs several objects at the same time (when it changes the game, the
//history viewer...): the state of those that aren't in use is kept in memory.
class N64Core
{
public:
	struct Impl;

private:
	std::unique_ptr<Impl> _impl;

	N64Core();

public:
	static constexpr uint32_t ClockRate = 187500000; //2 for each clock of the processor

	~N64Core();

	//Changes the order of the bytes to the one of the console (.z64). Returns false when this isn't a cartridge of this console.
	static bool ConvertRom(std::vector<uint8_t>& rom);
	static N64RomInfo ReadRomInfo(const std::vector<uint8_t>& rom);

	//Returns null when the game can't be loaded
	static std::unique_ptr<N64Core> Create(IN64CoreHost* host, N64Settings& settings);

	const N64RomInfo& GetRomInfo();
	bool IsPal();
	double GetFps();
	N64SaveType GetSaveType();

	//False when this computer's graphics card can't draw this console's graphics (there is only the picture of the few games that don't
	//need them)
	bool HasGraphics();

	//Number of clocks since the start
	uint64_t GetClock();

	//Line (0: the first one of the picture) and position in this line
	void GetScreenPosition(uint32_t& line, uint32_t& clock);

	//Like the console's reset button
	void Reset();

	//Returns false when the frame couldn't run (the engine is used by another console that is stopped in the middle of a frame)
	bool RunFrame(const N64Input& input, N64Frame& frame);

	void SetVideoSettings(const N64VideoSettings& settings);

	//The contents of the memories are in the order of the console only with these functions: the engine keeps groups of 4 bytes in the
	//order of this computer (offset ^ 3), except for the RSP's data. The processor's cache can have newer data than the RAM: these use it, too.
	uint8_t* GetMemory(N64MemoryId id, uint32_t& size);
	uint8_t ReadMemory(N64MemoryId id, uint32_t offset);
	void ReadMemory(N64MemoryId id, uint32_t offset, uint32_t count, uint8_t* out);
	void WriteMemory(N64MemoryId id, uint32_t offset, uint8_t value);

	//Frozen bytes keep their value, whatever writes to them (RDRAM and the RSP's memories)
	void SetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool isFrozen);
	void GetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool* out);

	//Debugger: what the engine gives to its host. The console is slower with the instructions, and doesn't use its recompiler then.
	struct Hooks
	{
		bool Instructions = false;
		bool Accesses = false;
		bool RspInstructions = false;
		bool RspAccesses = false;
	};
	void SetHooks(const Hooks& hooks);

	N64Registers GetRegisters();
	void SetRegisters(const N64Registers& regs); //Not the program counter
	uint64_t GetRegister(int id); //One of the 32 registers of the processor
	//The instruction that runs, in ProcessInstruction, ProcessRead and ProcessWrite (physical address)
	uint32_t GetInstructionAddress();
	uint64_t GetInstructionClock(); //When it started
	//$FFFFFFFF: the virtual memory has nothing at this address
	uint32_t GetPhysicalAddress(uint64_t address);
	uint32_t GetProgramCounter(); //Physical address, too
	void SetProgramCounter(uint32_t physicalAddress);

	N64RspRegisters GetRspRegisters();
	void SetRspRegisters(const N64RspRegisters& regs); //Only the scalar and the vector registers
	uint32_t GetRspRegister(int id);
	uint32_t GetRspProgramCounter();
	bool IsRspHalted();
	void SetRspProgramCounter(uint32_t address);

	//The debugger must see the next instructions (N64InstructionNeeds::SeeNext)
	void NeedInstructions(bool isRsp);
	//The debugger must see all the instructions again: what it needs has changed
	void ForgetInstructions();
	//A state was loaded while ProcessInstruction was running: the debugger is at the instruction of this state now
	bool IsStateLoaded();

	//Contents of the save file, empty when the game has none
	std::vector<uint8_t> GetSaveData();
	void SetSaveData(const std::vector<uint8_t>& data);
	std::vector<uint8_t> GetControllerPak(int port);
	void SetControllerPak(int port, const std::vector<uint8_t>& data);
	std::vector<uint8_t> GetClockData();
	void SetClockData(const std::vector<uint8_t>& data);

	//Codes of the GameShark (8033B21D 0008), used at each frame
	struct Cheat
	{
		uint32_t Address; //With the type of code in the upper byte
		uint16_t Value;
	};
	void SetCheats(const std::vector<Cheat>& cheats);

	//Adds the state at the end of "out"
	bool SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
};
