#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//The only door between MesenSP and Mednafen's PlayStation engine (../src). Its headers aren't used here.

enum class PsxMemoryId : uint8_t
{
	None,
	WorkRam, //2 MB
	Scratchpad, //1 KB
	VideoRam, //1 MB: 512 lines of 1024 pixels (16-bit)
	SoundRam, //512 KB
	MemoryCard1, //128 KB
	MemoryCard2,
	Bios, //512 KB
	Count
};

enum class PsxRegion : uint8_t
{
	Auto, //The one of the disc
	Japan,
	NorthAmerica,
	Europe
};

enum class PsxDeinterlaceMode : uint8_t
{
	Weave, //Both halves of the picture together
	Bob, //One half at a time
	Blend //Weave for what doesn't move, bob for the rest
};

struct PsxAddress
{
	int32_t Offset = -1;
	PsxMemoryId Memory = PsxMemoryId::None;
};

struct PsxSettings
{
	std::string DiscPath; //UTF-8. Disc, list of discs (.m3u) or program (PS-X EXE)
	std::vector<uint8_t> Bios; //512 KB. Empty: the free BIOS that is a part of the engine (OpenBIOS)
	PsxRegion Region = PsxRegion::Auto;
	bool SkipIntro = false; //Starts the game without the BIOS' animation
};

struct PsxDiscInfo
{
	bool IsProgram = false; //PS-X EXE
	std::string ProductId; //SLUS-00594
	std::string Title; //Name in the disc's header, often empty
	uint32_t EntryPoint = 0; //First instruction of the game's program, 0: unknown
	PsxRegion Region = PsxRegion::NorthAmerica;
};

struct PsxBiosInfo
{
	bool IsBios = false;
	PsxRegion Region = PsxRegion::NorthAmerica;
	std::string Version; //3.0A, empty when it's unknown
};

enum class PsxDeviceType : uint8_t
{
	None,
	ControlPad, //Digital
	DualShock,
	Mouse,
	NeGcon,
	GunCon,
	Justifier
};

//Buttons of all the devices (1 = pressed)
namespace PsxButtons
{
	enum PsxButtons : uint32_t
	{
		Select = 1 << 0,
		L3 = 1 << 1,
		R3 = 1 << 2,
		Start = 1 << 3,
		Up = 1 << 4,
		Right = 1 << 5,
		Down = 1 << 6,
		Left = 1 << 7,
		L2 = 1 << 8,
		R2 = 1 << 9,
		L1 = 1 << 10,
		R1 = 1 << 11,
		Triangle = 1 << 12,
		Circle = 1 << 13,
		Cross = 1 << 14,
		Square = 1 << 15,
		Analog = 1 << 16, //DualShock: changes the mode of the sticks

		MouseLeft = 1 << 0,
		MouseRight = 1 << 1,

		//GunCon: A and B. Justifier: the button at the back (A) and Start (B)
		Trigger = 1 << 0,
		GunA = 1 << 1,
		GunB = 1 << 2,

		NeGconR = 1 << 11,
		NeGconB = 1 << 12,
		NeGconA = 1 << 13
	};
}

struct PsxDeviceInput
{
	PsxDeviceType Type = PsxDeviceType::None;
	uint32_t Buttons = 0;

	//Position of the sticks, 0 to 255 (128: center)
	uint8_t LeftX = 128;
	uint8_t LeftY = 128;
	uint8_t RightX = 128;
	uint8_t RightY = 128;

	//neGcon: the twist (0 to 255, 128: center) and the pressure on the buttons I, II and L
	uint8_t Twist = 128;
	uint8_t Pressure[3] = {};

	//Mouse: movement. Guns: position on the picture.
	int32_t X = 0;
	int32_t Y = 0;

	//Guns: size of the picture. Offscreen: the gun doesn't point to the picture (reload)
	int32_t PictureWidth = 1;
	int32_t PictureHeight = 1;
	bool Offscreen = false;
};

struct PsxInput
{
	static constexpr int DeviceCount = 2;
	PsxDeviceInput Devices[DeviceCount];
};

struct PsxFrame
{
	const uint32_t* Pixels = nullptr; //$00RRGGBB
	int Pitch = 0; //in pixels
	int Width = 320; //256, 320, 368, 512 or 640. Up to 700 when a game uses the borders, too.
	int Height = 240; //240 (NTSC), 256 or 288 (PAL), twice as much when it's interlaced
	bool Interlaced = false;
	const int32_t* LineWidths = nullptr; //The lines can have different widths, 0: empty

	const int16_t* Audio = nullptr;
	int AudioCount = 0; //pairs of samples

	//Vibration of the controllers: small and big motor, 0 to 255
	uint8_t Rumble[PsxInput::DeviceCount][2] = {};
	bool AnalogMode[PsxInput::DeviceCount] = {}; //DualShock: the sticks are on

	const uint32_t* GetLine(int y, int& width) const
	{
		width = LineWidths[y];
		return Pixels + y * Pitch;
	}
};

struct PsxRegisters
{
	uint32_t R[32] = {};
	uint32_t HI = 0;
	uint32_t LO = 0;
	uint32_t PC = 0; //Address of the next instruction
	uint32_t NextPC = 0; //Address of the one after it
	uint32_t OpCode = 0; //Next instruction
	bool IsDelaySlot = false; //The next instruction is in the delay slot of a jump

	//Value that the last instruction has read from memory: it goes into its register after the next instruction
	uint8_t LoadRegister = 0;
	uint32_t LoadValue = 0;

	//Coprocessor 0
	uint32_t SR = 0;
	uint32_t CAUSE = 0;
	uint32_t EPC = 0;
	uint32_t BADA = 0;
	uint32_t BPC = 0;
	uint32_t BDA = 0;
	uint32_t TAR = 0;
	uint32_t DCIC = 0;
	uint32_t BDAM = 0;
	uint32_t BPCM = 0;

	//Coprocessor 2 (3D calculations)
	uint32_t GteData[32] = {};
	uint32_t GteControl[32] = {};

	bool Halted = false; //The DMA uses the memory
};

//A game runs the same instructions again and again. The debugger sees each one once in a frame, and all the ones that it asks for.
enum PsxInstructionNeeds : uint8_t
{
	SeeAgain = 1, //This instruction, each time that it runs
	SeeNext = 2 //The next instructions, until it says something else
};

//What the engine calls
class IPsxCoreHost
{
public:
	virtual ~IPsxCoreHost() = default;

	//The memories aren't at the same place anymore
	virtual void ProcessMemoryMoved() = 0;
	virtual void ProcessLogMessage(bool isError, const char* message) = 0;

	//Debugger (see SetHooks). The addresses only have 29 bits: those that select the use of the cache are removed.
	//Returns what the debugger needs next (PsxInstructionNeeds)
	virtual uint8_t ProcessInstruction(uint32_t pc, uint32_t opCode) = 0;
	//At the end of a frame: how many times more this instruction ran, without calling ProcessInstruction
	virtual void ProcessInstructionCount(uint32_t pc, uint32_t count) = 0;
	virtual void ProcessInterrupt(uint32_t returnAddress, uint32_t address) = 0;
	virtual void ProcessRead(uint32_t addr, uint32_t& value, uint8_t size, bool isDma) = 0;
	virtual void ProcessWrite(uint32_t addr, uint32_t& value, uint8_t size, bool isDma) = 0;
};

//A PlayStation. The engine only has one console, but MesenSP needs several objects at the same time (when it changes the game, the
//history viewer...): the state of those that aren't in use is kept in memory.
class PsxCore
{
public:
	struct Impl;

private:
	std::unique_ptr<Impl> _impl;

	PsxCore();

public:
	static constexpr int MaxWidth = 700;
	static constexpr int MaxHeight = 576;
	static constexpr uint32_t AudioRate = 44100;
	static constexpr uint32_t ClockRate = 33868800;
	static constexpr uint32_t ClocksPerLine = 2172; //Of the picture, rounded
	static constexpr uint32_t BiosSize = 0x80000;
	static constexpr uint32_t MemoryCardSize = 0x20000;

	~PsxCore();

	//Returns false when the file can't be opened. Lists of discs (.m3u): the first one.
	static bool ReadDiscInfo(const std::string& path, bool& isPsxDisc, PsxDiscInfo& info);

	//Files of all the discs of a game: the contents of a .m3u file, or the files with the same name (Disc 1, Disc 2...)
	static std::vector<std::string> GetDiscList(const std::string& path);

	static PsxBiosInfo GetBiosInfo(const std::vector<uint8_t>& bios);

	//Returns null when the game can't be loaded
	static std::unique_ptr<PsxCore> Create(IPsxCoreHost* host, const PsxSettings& settings);

	bool IsPal();
	double GetFps();

	//Number of clocks since the start
	uint64_t GetClock();

	//Line (0: the first one of the picture) and clock of the graphics chip in this line
	void GetScreenPosition(uint32_t& line, uint32_t& clock);

	const PsxDiscInfo& GetDiscInfo();

	//Like the console's reset button
	void Reset();

	//Returns false when the frame couldn't run (the engine is used by another console that is stopped in the middle of a frame)
	bool RunFrame(const PsxInput& input, PsxFrame& frame);

	void SetVideoOptions(PsxDeinterlaceMode deinterlaceMode);

	//Path of the disc in the drive, empty when it's open
	std::string GetDisc();
	//Opens the drive when the path is empty. Returns false when the disc can't be opened.
	bool SetDisc(const std::string& path);

	uint8_t* GetMemory(PsxMemoryId id, uint32_t& size);
	uint8_t ReadMemory(PsxMemoryId id, uint32_t offset);
	void WriteMemory(PsxMemoryId id, uint32_t offset, uint8_t value);

	//Addresses with 29 bits
	static PsxAddress GetAbsoluteAddress(uint32_t addr);
	static int64_t GetRelativeAddress(PsxAddress address);

	//Frozen bytes keep their value, whatever writes to them
	void SetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool frozen);
	void GetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool* out);

	//Debugger: what the engine gives to its host. The console is slower with the instructions.
	void SetHooks(bool instructions, bool accesses);

	//The registers of the coprocessor for 3D calculations need more time than all the others
	PsxRegisters GetRegisters(bool withGte = true);
	void SetRegisters(const PsxRegisters& regs); //Not the program counter
	uint32_t GetRegister(int id); //One of the 32 registers of the processor
	uint32_t GetProgramCounter();
	//Several instructions can run at the same clock: number of the one where the debugger is (0: the first one)
	uint8_t GetInstructionIndex();
	//The instruction that runs, in ProcessInstruction, ProcessRead and ProcessWrite
	uint32_t GetInstructionAddress();
	//The debugger must see the next instructions (PsxInstructionNeeds::SeeNext)
	void NeedInstructions();
	//The debugger must see all the instructions again: what it needs has changed
	void ForgetInstructions();
	void SetProgramCounter(uint32_t addr);

	//The debugger has loaded a state while a frame was running: the current instruction won't be run
	bool IsFrameAborted();

	//Memory cards: 128 KB, or empty when there is none
	std::vector<uint8_t> GetMemoryCard(int slot);
	void SetMemoryCard(int slot, const std::vector<uint8_t>& data);
	void SetMemoryCardConnected(int slot, bool connected);
	//True when the game wrote to them since the last call
	bool WasMemoryCardWritten();

	//Codes of the GameShark (80012345 0063), used at each frame
	struct Cheat
	{
		uint32_t Address; //With the type of code in the upper byte
		uint16_t Value;
	};
	void SetCheats(const std::vector<Cheat>& cheats);

	//While a frame is running, these only work when the debugger was called for an instruction.
	//Adds the state at the end of "out"
	bool SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
};
