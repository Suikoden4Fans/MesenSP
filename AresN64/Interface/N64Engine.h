#pragma once
#include "N64Core.h"

//Between ares' code and N64Core. Everything is global in ares: only one console can exist at a time, N64Core hides this.
namespace N64Engine
{
	struct Host
	{
		void* Context;
		void (*Log)(void* context, bool isError, const char* message);
	};

	struct Options
	{
		std::vector<uint8_t>* Rom; //In the engine's order (see N64Core::GetMemory)
		const N64RomInfo* Info;
		bool IsPal;
		N64SaveType SaveType;
		bool ExpansionPak;
	};

	//What the debugger wants to know (see IN64CoreHost)
	struct DebugHost
	{
		void* Context;
		uint8_t (*ProcessInstruction)(void* context, uint32_t address, uint32_t opCode);
		void (*ProcessInterrupt)(void* context, uint32_t returnAddress, uint32_t address, bool isInterrupt);
		uint32_t (*ProcessRead)(void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma);
		uint32_t (*ProcessWrite)(void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma);
		uint8_t (*ProcessRspInstruction)(void* context, uint32_t address, uint32_t opCode);
		void (*ProcessRspRead)(void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma);
		void (*ProcessRspWrite)(void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma);
	};

	void SetHost(const Host& host);
	void SetDebugHost(const DebugHost& host);
	void SetRunHost(const DebugHost& host);
	//Another thread uses the engine from now on (only one at a time does)
	void SetThread();
	void LogMessage(bool isError, const char* message);

	bool Load(const Options& options);
	void Unload();
	void Reset();
	bool HasGraphics();

	void SetVideoSettings(const N64VideoSettings& settings);
	void SetDevice(int port, N64DeviceType type, N64PakType pak);
	void SetInput(int port, const N64DeviceInput& input);

	void RunFrame(N64Frame& frame);
	double GetFps();
	uint64_t GetClock();
	void GetScreenPosition(uint32_t& line, uint32_t& clock);

	uint8_t* GetMemory(N64MemoryId id, uint32_t& size);
	//The engine keeps each group of 4 bytes in the order of this computer, except for the RSP's data: byte 0 is at position 0 ^ 3
	constexpr uint32_t GetByteOrder(N64MemoryId id)
	{ return id == N64MemoryId::RspDmem ? 0 : 3; }
	void ReadMemory(N64MemoryId id, uint32_t offset, uint32_t count, uint8_t* out);
	void WriteMemory(N64MemoryId id, uint32_t offset, uint8_t value);

	//Frozen bytes keep their value, whatever the game writes
	void SetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool isFrozen);
	void GetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool* out);
	void ClearFrozen();
	void RestoreRam(); //Everything can have written there: the graphics card...
	void RefreshFrozen(); //After a state is loaded: they keep their new values
	void UpdateFrozen(N64MemoryId id, uint32_t offset, uint8_t value); //The user has changed this byte

	//---- Debugger (N64DebugRun.cpp) ----

	void SetInstructionHooks(bool processor, bool rsp);
	void SetAccessHooks(bool processor, bool rsp);
	bool HasRspAccessHooks();
	void ForgetInstructions();
	void NeedInstructions(bool isRsp);
	//isShown: the debugger already had the next instruction when the state was saved
	void SetStateLoaded(bool isShown);
	bool IsInstructionShown();
	bool IsStateLoaded();
	//The recompiler's block that the processor is in (only while the debugger runs the instructions)
	void GetCurrentBlock(bool& isActive, bool& isConditional, uint32_t& endAddress);
	void SetCurrentBlock(bool isActive, bool isConditional, uint32_t endAddress);

	N64Registers GetRegisters();
	void SetRegisters(const N64Registers& regs);
	uint64_t GetRegister(int id);
	uint32_t GetInstructionAddress();
	uint64_t GetInstructionClock();
	uint32_t GetProgramCounter();
	uint32_t GetPhysicalAddress(uint64_t address);
	void SetProgramCounter(uint32_t address);

	N64RspRegisters GetRspRegisters();
	void SetRspRegisters(const N64RspRegisters& regs);
	uint32_t GetRspRegister(int id);
	uint32_t GetRspProgramCounter();
	bool IsRspHalted();
	void SetRspProgramCounter(uint32_t address);

	//Animal Forest has a clock: 32 bytes, empty when the cartridge has none
	std::vector<uint8_t> GetClockData();
	void SetClockData(const std::vector<uint8_t>& data);

	void SetCheats(const std::vector<N64Core::Cheat>& cheats);

	void SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
}
