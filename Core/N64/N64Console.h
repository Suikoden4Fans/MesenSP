#pragma once
#include "pch.h"
#include "AresN64/Interface/N64Core.h"
#include "N64/N64Types.h"
#include "Shared/Interfaces/IConsole.h"
#include "Shared/SettingTypes.h"

class Emulator;
class N64ControlManager;
class N64Debugger;

//Nintendo 64. The console itself is emulated by ares (AresN64 folder)
class N64Console final : public IConsole, public IN64CoreHost
{
private:
	Emulator* _emu = nullptr;

	unique_ptr<N64Core> _core;
	unique_ptr<N64ControlManager> _controlManager;

	uint32_t _frameCount = 0;

	//The picture is shown while the next one is made
	vector<uint32_t> _frameBuffers[2];
	uint8_t _currentBuffer = 0;
	FrameInfo _frameSize = {};

	bool _vibration = false;

	//Next instruction of each processor, for the debugger
	N64Instruction _instructions[2] = {};
	uint8_t _instructionNeeds = 0; //N64InstructionNeeds
	N64Core::Hooks _hooks;
	N64Core::Hooks _previousHooks; //At the start of the last frame

	//Contents of the save files
	vector<uint8_t> _savedData;
	vector<uint8_t> _savedPaks[N64Input::DeviceCount];
	string _saveName;
	vector<uint8_t> _lastData;
	uint32_t _saveDelay = 0;

	void LogRomInfo(VirtualFile& romFile, const N64RomInfo& info);
	void LoadBattery();
	void LoadControllerPak(int port);
	void CheckSaveData();
	void RegisterMemory();

	N64VideoSettings GetVideoSettings();
	void UpdateFrameBuffer(const N64Frame& frame);
	void UpdateVibration(const N64Frame& frame);
	void UpdateCheats();
	void ProcessDebuggerEndOfFrame();
	N64Debugger* GetDebugger(CpuType type);
	bool NeedInstructionHooks(CpuType type);

	template<CpuType type> uint8_t ProcessInstruction(const N64Instruction& instruction);
	template<CpuType type> void ProcessRead(uint32_t position, uint32_t& value, uint8_t size, bool isDma);
	template<CpuType type> void ProcessWrite(uint32_t position, uint32_t& value, uint8_t size, bool isDma);

public:
	static vector<string> GetSupportedExtensions() { return { ".z64", ".n64", ".v64" }; }
	static vector<string> GetSupportedSignatures() { return { "\x80\x37\x12\x40", "\x40\x12\x37\x80", "\x37\x80\x40\x12" }; } //The 3 orders of the bytes

	N64Console(Emulator* emu);
	virtual ~N64Console();

	Emulator* GetEmulator() { return _emu; }
	N64Core* GetCore() { return _core.get(); }

	static MemoryType GetMemoryType(N64MemoryId id);
	static N64MemoryId GetMemoryId(MemoryType type);

	LoadRomResult LoadRom(VirtualFile& romFile) override;

	void Reset() override;
	void RunFrame() override;

	void SaveBattery() override;

	BaseControlManager* GetControlManager() override;
	ConsoleRegion GetRegion() override;
	ConsoleType GetConsoleType() override;
	vector<CpuType> GetCpuTypes() override;
	RomFormat GetRomFormat() override;
	double GetFps() override;
	PpuFrameInfo GetPpuFrame() override;
	uint32_t GetFrameCount() override;
	BaseVideoFilter* GetVideoFilter(bool getDefaultFilter) override;
	string GetHash(HashType hashType) override;

	uint64_t GetMasterClock() override;
	uint32_t GetMasterClockRate() override;

	AudioTrackInfo GetAudioTrackInfo() override;
	void ProcessAudioPlayerAction(AudioPlayerActionParams p) override;

	//The addresses of the processor's memory are those of DebugUtilities::GetN64Position
	static AddressInfo GetAbsoluteAddress(uint32_t relAddress, CpuType cpuType);
	AddressInfo GetAbsoluteAddress(AddressInfo& relAddress) override;
	AddressInfo GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType) override;
	uint8_t DebugRead(uint32_t addr, CpuType cpuType);
	void DebugRead(uint32_t addr, uint32_t count, uint8_t* out, CpuType cpuType);
	void DebugWrite(uint32_t addr, uint8_t value, CpuType cpuType);

	//Offsets in a memory
	uint8_t ReadMemory(MemoryType type, uint32_t offset);
	void ReadMemory(MemoryType type, uint32_t offset, uint32_t count, uint8_t* out);
	void WriteMemory(MemoryType type, uint32_t offset, uint8_t value);

	//Debugger
	const N64Instruction& GetInstruction(CpuType type) { return _instructions[type == CpuType::N64Rsp ? 1 : 0]; }
	void UpdateInstruction(CpuType type);
	void SetInstructionNeeds(uint8_t needs) { _instructionNeeds = needs; }
	void UpdateHooks();
	void StartRewindSegment();
	void ProcessDebuggerChanges();
	void SetProgramCounter(uint32_t position, CpuType type);
	//Address used by the processor -> address of the debugger (above N64MemorySize when there is nothing)
	uint32_t GetPosition(uint64_t address);

	N64CpuState GetCpuState();
	void SetCpuState(const N64CpuState& state);
	N64RspState GetRspState();
	void SetRspState(const N64RspState& state);

	N64PpuState GetPpuState();
	N64State GetState();
	void GetConsoleState(BaseState& state, ConsoleType consoleType) override;

	void ProcessNotification(ConsoleNotificationType type, void* parameter) override;

	void Serialize(Serializer& s) override;

	//Called by the engine
	void ProcessMemoryMoved() override;
	void ProcessLogMessage(bool isError, const char* message) override;
	uint8_t ProcessInstruction(uint32_t address, uint32_t opCode) override;
	void ProcessInterrupt(uint32_t returnAddress, uint32_t address, bool isInterrupt) override;
	void ProcessRead(uint32_t address, uint32_t& value, uint8_t size, bool isDma) override;
	void ProcessWrite(uint32_t address, uint32_t& value, uint8_t size, bool isDma) override;
	uint8_t ProcessRspInstruction(uint32_t address, uint32_t opCode) override;
	void ProcessRspRead(uint32_t address, uint32_t value, uint8_t size, bool isDma) override;
	void ProcessRspWrite(uint32_t address, uint32_t value, uint8_t size, bool isDma) override;
};
