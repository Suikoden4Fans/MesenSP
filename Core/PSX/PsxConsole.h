#pragma once
#include "pch.h"
#include "MednafenPsx/Interface/PsxCore.h"
#include "PSX/PsxTypes.h"
#include "Shared/Interfaces/IConsole.h"
#include "Shared/SettingTypes.h"
#include "Utilities/SimpleLock.h"

class Emulator;
class PsxControlManager;
class PsxDebugger;

//Sony PlayStation. The console itself is emulated by Mednafen (MednafenPsx folder)
class PsxConsole final : public IConsole, public IPsxCoreHost
{
private:
	//Time between the moments when the drive is opened and closed, when the disc is changed
	static constexpr uint32_t OpenDriveFrames = 120;

	Emulator* _emu = nullptr;

	unique_ptr<PsxCore> _core;
	unique_ptr<PsxControlManager> _controlManager;

	uint32_t _frameCount = 0;
	uint32_t* _frameBuffer = nullptr;
	FrameInfo _frameSize = {}; //Size in the buffer
	FrameInfo _pictureSize = {}; //Without the scale of the high resolution modes

	uint16_t _vibration[2] = {}; //Small and big motor

	//Contents of the save files. Their name is the one of the first disc, whichever disc was opened.
	string _saveName;
	vector<uint8_t> _savedMemoryCards[2];
	uint32_t _saveDelay = 0;

	//Disc that goes into the drive when the counter reaches 0
	string _nextDisc;
	uint32_t _openDriveCounter = 0;

	//The interface's thread asks for another disc, and shows the current one
	SimpleLock _discLock;
	string _romPath;
	string _requestedDisc;
	bool _hasDiscRequest = false;
	string _currentDisc;

	//Next instruction, for the debugger
	PsxInstruction _instruction = {};
	uint8_t _instructionNeeds = 0; //PsxInstructionNeeds
	bool _instructionHooks = false;

	void LogDiscInfo(VirtualFile& romFile, const PsxDiscInfo& info);
	bool LoadBios(PsxSettings& settings, PsxRegion region);
	void LoadMemoryCards();
	void RegisterMemory();

	void UpdateSettings();
	void UpdateFrameBuffer(const PsxFrame& frame);
	void UpdateVibration(const PsxFrame& frame);
	void UpdateCheats();
	void ProcessDiscChange();
	void UpdateCurrentDisc();
	PsxDebugger* GetDebugger();
	bool NeedInstructionHooks();
	void ProcessDebuggerEndOfFrame();

public:
	static vector<string> GetSupportedExtensions() { return { ".cue", ".ccd", ".chd", ".m3u", ".toc", ".exe", ".psx", ".psexe" }; }
	static vector<string> GetSupportedSignatures() { return {}; }

	PsxConsole(Emulator* emu);
	virtual ~PsxConsole();

	Emulator* GetEmulator() { return _emu; }
	PsxCore* GetCore() { return _core.get(); }

	static MemoryType GetMemoryType(PsxMemoryId id);
	static PsxMemoryId GetMemoryId(MemoryType type);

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

	//Discs of the game (files), the one that is in the drive, and the one that the user wants to put in it.
	//These functions can be used by any thread, without stopping the emulation.
	vector<string> GetDiscList();
	string GetCurrentDisc();
	void ChangeDisc(string path);

	//The addresses of the processor's memory are those of DebugUtilities::GetPsxPosition
	AddressInfo GetAbsoluteAddress(uint32_t relAddress);
	AddressInfo GetAbsoluteAddress(AddressInfo& relAddress) override;
	AddressInfo GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType) override;
	uint8_t DebugRead(uint32_t addr);
	void DebugWrite(uint32_t addr, uint8_t value);

	//Offsets in a memory
	uint8_t ReadMemory(MemoryType type, uint32_t offset);
	void WriteMemory(MemoryType type, uint32_t offset, uint8_t value);

	PsxCpuState GetCpuState(bool withGte);
	void SetCpuState(PsxCpuState& state);
	PsxPpuState GetPpuState();
	PsxState GetState();
	const PsxInstruction& GetInstruction() { return _instruction; }
	void SetInstructionNeeds(uint8_t needs) { _instructionNeeds = needs; }
	void UpdateInstruction();
	void GetConsoleState(BaseState& state, ConsoleType consoleType) override;

	void ProcessNotification(ConsoleNotificationType type, void* parameter) override;

	void Serialize(Serializer& s) override;

	//Called by the engine
	void ProcessMemoryMoved() override;
	void ProcessLogMessage(bool isError, const char* message) override;
	uint8_t ProcessInstruction(uint32_t pc, uint32_t opCode) override;
	void ProcessInstructionCount(uint32_t pc, uint32_t count) override;
	void ProcessInterrupt(uint32_t returnAddress, uint32_t address) override;
	void ProcessRead(uint32_t addr, uint32_t& value, uint8_t size, bool isDma) override;
	void ProcessWrite(uint32_t addr, uint32_t& value, uint8_t size, bool isDma) override;
};
