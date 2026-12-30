#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//The only door between MesenSP and Flycast's engine (../src). Its headers aren't used here: they need other compiler options.

enum class DreamcastMemoryId : uint8_t
{
	None,
	WorkRam, //16 MB
	VideoRam, //8 MB
	SoundRam, //2 MB
	Bios, //2 MB
	Flash, //128 KB: the console's settings
	Count
};

struct DreamcastAddress
{
	int32_t Offset = -1;
	DreamcastMemoryId Memory = DreamcastMemoryId::None;
};

enum class DreamcastRegion : uint8_t
{
	Japan,
	America,
	Europe,
	Auto //The one of the disc
};

enum class DreamcastBroadcast : uint8_t
{
	Ntsc,
	Pal,
	PalM,
	PalN,
	Auto //The one of the region
};

enum class DreamcastLanguage : uint8_t
{
	Japanese,
	English,
	German,
	French,
	Spanish,
	Italian
};

enum class DreamcastCable : uint8_t
{
	Vga,
	Rgb,
	Composite
};

enum class DreamcastBios : uint8_t
{
	Auto, //The console's BIOS when its file is there
	BuiltIn, //The engine's own one: no file needed
	Console
};

struct DreamcastSettings
{
	std::string DiscPath; //UTF-8
	std::string BiosPath; //UTF-8, empty when there is no file
	DreamcastRegion Region = DreamcastRegion::Auto;
	DreamcastBroadcast Broadcast = DreamcastBroadcast::Auto;
	DreamcastLanguage Language = DreamcastLanguage::English;
	DreamcastCable Cable = DreamcastCable::Composite;
	DreamcastBios Bios = DreamcastBios::Auto;
	uint32_t Time = 1577836800; //Seconds since 1970, without time zone

	//Saved data, empty when there isn't any (see GetMemoryCard and GetFlash)
	std::vector<uint8_t> MemoryCards[4];
	std::vector<uint8_t> Flash;
};

struct DreamcastVideoSettings
{
	int Scale = 1; //1: 640x480, 2: 1280x960...
	bool AccurateTransparency = false; //For each pixel instead of each triangle (slower)
	bool AccuratePicture = false; //The complete emulation of the picture memory (slower, always 640x480)
	bool Widescreen = false; //16:9: shows more of the 3D scenes
	int AnisotropicFiltering = 1;
	int TextureFiltering = 0; //0: like the game, 1: sharp, 2: smooth
	bool ShowMemoryCardScreen = false;

	bool operator==(const DreamcastVideoSettings& o) const
	{
		return (
			Scale == o.Scale && AccurateTransparency == o.AccurateTransparency && AccuratePicture == o.AccuratePicture && Widescreen == o.Widescreen &&
			AnisotropicFiltering == o.AnisotropicFiltering && TextureFiltering == o.TextureFiltering && ShowMemoryCardScreen == o.ShowMemoryCardScreen);
	}
};

//For games that are slow on the real console
struct DreamcastSpeedSettings
{
	int Processor = 100; //Speed of the SH-4: % of the real one's
	bool FastDisc = false; //The drive doesn't need any time to read the data

	bool operator==(const DreamcastSpeedSettings& o) const { return Processor == o.Processor && FastDisc == o.FastDisc; }
};

struct DreamcastDiscInfo
{
	std::string ProductId;
	std::string Title;
	std::string Areas; //Letters of the regions: J, U, E
	int DiscNumber = 1;
	int DiscCount = 1;
};

enum class DreamcastDeviceType : uint8_t
{
	None,
	Controller,
	ArcadeStick,
	Mouse,
	LightGun
};

//Bits of the controllers (1 = pressed)
namespace DreamcastButtons
{
	enum DreamcastButtons : uint32_t
	{
		C = 1 << 0,
		B = 1 << 1,
		A = 1 << 2,
		Start = 1 << 3,
		Up = 1 << 4,
		Down = 1 << 5,
		Left = 1 << 6,
		Right = 1 << 7,
		Z = 1 << 8,
		Y = 1 << 9,
		X = 1 << 10
	};
}

struct DreamcastDeviceInput
{
	DreamcastDeviceType Type = DreamcastDeviceType::None;

	//What is in the two slots of the controller
	bool HasMemoryCard = true;
	bool HasVibrationPack = false;

	//Controllers: DreamcastButtons. Mouse: A (left), B (right), Start (middle). Gun: A (trigger), B, Start.
	uint32_t Buttons = 0;

	//Controller: -32768 to 32767, and 0 to 255
	int16_t StickX = 0;
	int16_t StickY = 0;
	uint8_t LeftTrigger = 0;
	uint8_t RightTrigger = 0;

	//Mouse: movement. Gun: position on the picture (640x480), negative outside of it
	int16_t X = 0;
	int16_t Y = 0;
};

struct DreamcastInput
{
	static constexpr int PortCount = 4;
	DreamcastDeviceInput Ports[PortCount];
};

struct DreamcastFrame
{
	const uint32_t* Pixels = nullptr; //$00RRGGBB
	int Width = 640;
	int Height = 480;
	double AspectRatio = 4.0 / 3;

	const int16_t* Audio = nullptr;
	int AudioCount = 0; //pairs of samples
};

enum class DreamcastCpuId : uint8_t
{
	Main, //SH-4
	Sound //ARM7
};

struct DreamcastSh4Registers
{
	uint32_t R[16] = {};
	uint32_t Bank[8] = {}; //R0 to R7 of the other bank
	uint32_t PC = 0;
	uint32_t PR = 0;
	uint32_t GBR = 0;
	uint32_t VBR = 0;
	uint32_t MACH = 0;
	uint32_t MACL = 0;
	uint32_t SR = 0;
	uint32_t SSR = 0;
	uint32_t SPC = 0;
	uint32_t SGR = 0;
	uint32_t DBR = 0;

	//Floating point: the bits of each value
	uint32_t FR[16] = {};
	uint32_t XF[16] = {};
	uint32_t FPUL = 0;
	uint32_t FPSCR = 0;
};

struct DreamcastArm7Registers
{
	uint32_t R[16] = {}; //R15: address of the next instruction
	uint32_t CPSR = 0;
	uint32_t SPSR = 0;
	bool Enabled = false; //Games turn this processor on
};

//Which instructions of the main processor the debugger must see
enum class DreamcastHookMode : uint8_t
{
	None,
	Selected, //Calls, returns, interrupts, and those of DreamcastHooks: games are nearly as fast as without the debugger
	All //Much slower
};

//29-bit addresses, without the copies of each memory (see DreamcastCore::GetRelativeAddress)
struct DreamcastAddressRange
{
	uint32_t Start = 0;
	uint32_t End = 0;

	bool operator==(const DreamcastAddressRange& o) const { return Start == o.Start && End == o.End; }
	bool Contains(uint32_t address) const { return address >= Start && address <= End; }
};

struct DreamcastHooks
{
	DreamcastHookMode Main = DreamcastHookMode::None;
	bool Sound = false; //All the instructions of the sound processor

	//Only for "Selected": the instructions at these addresses, and those that read or write these addresses
	std::vector<DreamcastAddressRange> Instructions;
	std::vector<DreamcastAddressRange> Reads;
	std::vector<DreamcastAddressRange> Writes;

	bool operator==(const DreamcastHooks& o) const
	{ return Main == o.Main && Sound == o.Sound && Instructions == o.Instructions && Reads == o.Reads && Writes == o.Writes; }
};

//Line of the picture that is being drawn, and number of clocks of the main processor since the start of this line
struct DreamcastScreenPosition
{
	uint32_t Line = 0;
	uint32_t LineCount = 525;
	uint32_t Clock = 0;
	uint32_t ClocksPerLine = 6355;
};

//What the engine calls
class IDreamcastCoreHost
{
public:
	virtual ~IDreamcastCoreHost() = default;

	virtual void ProcessLogMessage(bool isError, const char* message) = 0;

	//Power: 0 to 1
	virtual void ProcessVibration(int port, float power, uint32_t milliseconds) = 0;

	//Debugger (see DreamcastCore::SetHooks). The addresses are like those of DreamcastAddressRange, except the ones of the registers that
	//are inside the main processor ($E0000000 and above).
	virtual void ProcessInstruction(DreamcastCpuId cpu, uint32_t pc, uint32_t opCode) = 0;
	//Main processor: after a call or a return (and its delay slot). ProcessInstruction isn't always called for them before.
	virtual void ProcessJump(uint32_t source, uint16_t opCode, uint32_t destination) = 0;
	//True when another thread waits until ProcessInstruction is called
	virtual bool HasBreakRequest() = 0;
	virtual void ProcessInterrupt(DreamcastCpuId cpu, uint32_t returnAddress, uint32_t address) = 0;
	virtual void ProcessRead(DreamcastCpuId cpu, uint32_t addr, uint32_t& value, uint8_t size) = 0;
	virtual void ProcessWrite(DreamcastCpuId cpu, uint32_t addr, uint32_t& value, uint8_t size) = 0;
	//The main processor is going to run these instructions for the first time, without calling ProcessInstruction
	virtual void ProcessNewCode(uint32_t addr, uint32_t size, uint32_t fpscr) = 0;
};

//A Dreamcast. The engine only has one console, but MesenSP needs several objects at the same time (when it changes the game, the
//history viewer...): the state of those that aren't in use is kept in memory.
class DreamcastCore
{
public:
	struct Impl;

private:
	std::unique_ptr<Impl> _impl;

	DreamcastCore();

public:
	static constexpr uint32_t AudioRate = 44100;
	static constexpr uint32_t ClockRate = 200000000;
	static constexpr uint32_t MemoryCardSize = 128 * 1024;

	~DreamcastCore();

	//Returns false when the file can't be opened. Lists of discs (.m3u): the first one.
	static bool ReadDiscInfo(const std::string& path, bool& isDreamcastDisc, DreamcastDiscInfo& info);

	//Returns null when the game can't be loaded
	static std::unique_ptr<DreamcastCore> Create(IDreamcastCoreHost* host, const DreamcastSettings& settings);

	const DreamcastDiscInfo& GetDiscInfo();

	double GetFps();
	bool IsPal();

	//Number of clocks since the start
	uint64_t GetClock();

	DreamcastScreenPosition GetScreenPosition();

	//Name of the graphics card, empty when there is no picture because DirectX 11 (OpenGL on Linux) doesn't work
	static std::string GetGraphicsCard();

	//Turns the console off and on again
	void Reset();

	//Returns false when the frame couldn't run (the engine is used by another console, or an error in the engine)
	bool RunFrame(const DreamcastInput& input, DreamcastFrame& frame);

	void SetVideoSettings(const DreamcastVideoSettings& settings);
	void SetSpeedSettings(const DreamcastSpeedSettings& settings);

	//Path of the disc in the drive, empty when it's open
	std::string GetDisc();
	//Opens the drive when the path is empty. Returns false when the disc can't be opened.
	bool SetDisc(const std::string& path);

	uint8_t* GetMemory(DreamcastMemoryId id, uint32_t& size);
	void WriteMemory(DreamcastMemoryId id, uint32_t offset, uint8_t value);

	//Addresses of the SH-4: only their 29 lower bits are used
	static DreamcastAddress GetAbsoluteAddress(uint32_t addr);
	static int64_t GetRelativeAddress(DreamcastAddress address);

	//Games made with Windows CE use virtual addresses: returns the real one, or -1 when the page isn't known
	int64_t GetRealAddress(uint32_t addr);

	//Frozen bytes: their value is written again after a few instructions when the game changes it
	void SetFrozen(DreamcastMemoryId id, uint32_t offset, uint32_t count, bool frozen);
	void GetFrozen(DreamcastMemoryId id, uint32_t offset, uint32_t count, bool* out);

	//Contents of the memory card (VMU) in the first slot of a controller: 128 KB, or empty when it was never used
	std::vector<uint8_t> GetMemoryCard(int port);
	//The console's settings
	std::vector<uint8_t> GetFlash();

	//Debugger: what the engine gives to its host, from the next instruction of the main processor
	void SetHooks(const DreamcastHooks& hooks);

	DreamcastSh4Registers GetSh4Registers();
	DreamcastArm7Registers GetArm7Registers();
	//The program counters don't change (see SetProgramCounter). Sound processor: only R0 to R14, and CPSR without its mode.
	void SetSh4Registers(const DreamcastSh4Registers& regs);
	void SetArm7Registers(const DreamcastArm7Registers& regs);
	void SetProgramCounter(DreamcastCpuId cpu, uint32_t addr);

	//Address like those that the host receives, stack pointer, FPSCR, number of clocks of the processor since the start
	uint32_t GetProgramCounter(DreamcastCpuId cpu);
	uint32_t GetStackPointer(DreamcastCpuId cpu);
	uint32_t GetFpscr();
	uint64_t GetCycleCount(DreamcastCpuId cpu);

	//False while the debugger is in the middle of an instruction of the main processor, or in the sound processor: the states
	//can't be saved, and the program counter can't be changed
	bool IsBetweenInstructions();
	//The instruction after a jump, which runs before it
	bool IsDelaySlot();

	//The debugger has loaded a state while a frame was running: the current instruction won't be run
	bool IsFrameAborted();

	//Values that are written at each frame. Conditions: the next cheat is only used when the condition is true
	struct Cheat
	{
		enum class Condition : uint8_t
		{
			None,
			Equal,
			NotEqual,
			Greater,
			Less
		};

		uint32_t Address;
		uint32_t Value;
		uint8_t Size; //1, 2 or 4 bytes
		Condition Type;
	};
	void SetCheats(const std::vector<Cheat>& cheats);

	//Adds the state at the end of "out"
	bool SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
};
