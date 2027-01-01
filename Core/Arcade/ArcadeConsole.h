#pragma once
#include "pch.h"
#include "Arcade/ArcadeGameList.h"
#include "Arcade/ArcadeTypes.h"
#include "Shared/Interfaces/IConsole.h"

class ArcadeBoard;
class ArcadeControlManager;
class ArcadeM68k;
class ArcadeZ80;
class Emulator;
class VirtualFile;

//Arcade games (MAME's .zip files)
class ArcadeConsole final : public IConsole
{
private:
	Emulator* _emu = nullptr;

	unique_ptr<ArcadeM68k> _cpu;
	unique_ptr<ArcadeZ80> _soundCpu;
	unique_ptr<ArcadeBoard> _board;
	unique_ptr<ArcadeControlManager> _controlManager;

	const ArcadeGameTable* _gameTable = nullptr;
	const ArcadeGameInfo* _gameInfo = nullptr;
	string _hash;

	void ProcessEndOfFrame();

public:
	static vector<string> GetSupportedExtensions() { return { ".zip", ".7z" }; }
	static vector<string> GetSupportedSignatures() { return {}; }

	ArcadeConsole(Emulator* emu);
	virtual ~ArcadeConsole();

	Emulator* GetEmulator() { return _emu; }
	ArcadeM68k* GetCpu() { return _cpu.get(); }
	ArcadeZ80* GetSoundCpu() { return _soundCpu.get(); }
	ArcadeBoard* GetBoard() { return _board.get(); }
	ArcadeControlManager* GetArcadeControlManager() { return _controlManager.get(); }
	const ArcadeGameTable* GetGameTable() { return _gameTable; }
	const ArcadeGameInfo* GetGameInfo() { return _gameInfo; }

	void InitializeRam(uint8_t* memory, uint32_t size);

	//Title of the game and switches of its board, for the application (see ArcadeGameInfo.cs)
	string GetDescription();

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
	void GetScreenRotationOverride(uint32_t& rotation) override;
	string GetHash(HashType hashType) override;

	uint64_t GetMasterClock() override;
	uint32_t GetMasterClockRate() override;

	AudioTrackInfo GetAudioTrackInfo() override;
	void ProcessAudioPlayerAction(AudioPlayerActionParams p) override;

	AddressInfo GetAbsoluteAddress(AddressInfo& relAddress) override;
	AddressInfo GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType) override;

	//Debugger: memory of the processors, without side effects
	uint8_t DebugRead(uint32_t addr, CpuType cpuType);
	void DebugReadAll(uint8_t* buffer, CpuType cpuType);
	void DebugWrite(uint32_t addr, uint8_t value, CpuType cpuType);

	ArcadeState GetState();
	void GetConsoleState(BaseState& state, ConsoleType consoleType) override;

	void Serialize(Serializer& s) override;
};
