#pragma once
#include "PsxCore.h"

//Between Mednafen's code and PsxCore. Everything is global in Mednafen: only one console can exist at a time, PsxCore hides this.
//The functions are in PsxEngine.inc, which is a part of psx.cpp.
namespace PsxEngine
{
	struct Host
	{
		void* Context;
		void (*Log)(void* context, bool isError, const char* message);

		//Debugger. The addresses are those of ToDebuggerAddress. ProcessRead and ProcessWrite return the value to use.
		uint8_t (*ProcessInstruction)(void* context, uint32_t pc, uint32_t opCode);
		void (*ProcessInstructionCount)(void* context, uint32_t pc, uint32_t count);
		void (*ProcessInterrupt)(void* context, uint32_t returnAddress, uint32_t address);
		uint32_t (*ProcessRead)(void* context, uint32_t addr, uint32_t value, uint8_t size, bool isDma);
		uint32_t (*ProcessWrite)(void* context, uint32_t addr, uint32_t value, uint8_t size, bool isDma);
	};

	struct Options
	{
		std::string DiscPath;
		const std::vector<uint8_t>* Bios;
		PsxRegion Region;
		bool SkipIntro;
	};

	struct Frame
	{
		//Lines of the picture (FirstLine: position of the first one in the graphics chip's count). With interlacing: twice as many, and
		//only those of one half (Field: 0 or 1) were drawn.
		const uint32_t* Pixels;
		int Pitch;
		int FirstLine;
		int LineCount;
		bool Interlaced;
		int Field;
		const int32_t* LineWidths; //Width with the borders: 280, 350, 400, 560 or 700. Other values: nothing was drawn

		const int16_t* Audio;
		int AudioCount;
		int64_t Clocks; //Duration of the frame
	};

	//What the debugger needs in a state, and that isn't in the engine's state
	struct Position
	{
		uint8_t IsInFrame; //In the middle of a frame: stopped by the debugger before an instruction, which the debugger already knows
		uint8_t IsPictureStarted;
		uint64_t FrameClocks; //Since the start of the frame
		uint8_t InstructionIndex; //See GetInstructionIndex
	};

	void SetHost(const Host& host);

	bool Load(const Options& options, PsxDiscInfo& info, bool& isPal);
	void Unload();
	void Reset();

	//buttons: those of the first controller, for the cheats. Returns false when a state was loaded by the debugger while the frame was
	//running: nothing else of this frame must be used
	bool RunFrame(Frame& frame, uint32_t buttons);

	//The part of the signal that the game uses, from the graphics chip's registers. Horizontally: in clocks (2 to 10 for each pixel)
	struct DisplayArea
	{
		int Left;
		int Right;
		int Top;
		int Bottom;
		int FirstClock; //Position of the first pixel of the lines
	};
	DisplayArea GetDisplayArea();

	void GetScreenPosition(uint32_t& line, uint32_t& clock);
	//NTSC or PAL signal, and both halves of the picture or only one
	void GetVideoMode(bool& isPalSignal, bool& isInterlaced);
	int64_t GetFrameClocks(); //Since the start of the frame that is running, 0 between two frames

	//data must stay valid: 16 bytes, in the format of the device
	void SetDevice(int port, PsxDeviceType type, uint8_t* data);

	//Puts a disc in the drive, or opens the drive (empty path). Returns false when the file can't be opened.
	bool SetDisc(const std::string& path);

	uint8_t* GetMemory(PsxMemoryId id, uint32_t& size);
	void WriteMemory(PsxMemoryId id, uint32_t offset, uint8_t value);

	void SetMemoryCardConnected(int slot, bool connected);
	void SetMemoryCard(int slot, const uint8_t* data);
	bool WasMemoryCardWritten();

	void SetCheats(const std::vector<PsxCore::Cheat>& cheats);

	//Changes with the BIOS: a state only works with the BIOS that was used when it was saved
	uint32_t GetBiosId();
	bool SaveState(std::vector<uint8_t>& out, Position& position);
	bool LoadState(const uint8_t* data, uint32_t size, const Position& position);

	void SetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool frozen);
	void GetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool* out);
	//After a state is loaded: the frozen bytes keep their new values
	void RefreshFrozen();

	void SetHooks(bool instructions, bool accesses);
	//Nothing is frozen, no hooks
	void ClearDebugger();

	PsxRegisters GetRegisters(bool withGte = true);
	void SetRegisters(const PsxRegisters& regs);
	uint32_t GetRegister(int id);
	uint32_t GetProgramCounter();
	uint8_t GetInstructionIndex();
	uint32_t GetInstructionAddress();
	void NeedInstructions();
	void ForgetInstructions();
	void SetProgramCounter(uint32_t addr);
	bool IsFrameAborted();
}
