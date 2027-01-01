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
		const std::vector<uint8_t>* Rom;
		const N64RomInfo* Info;
		bool IsPal;
		N64SaveType SaveType;
		bool ExpansionPak;
	};

	void SetHost(const Host& host);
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
	void ReadMemory(N64MemoryId id, uint32_t offset, uint32_t count, uint8_t* out);
	void WriteMemory(N64MemoryId id, uint32_t offset, uint8_t value);

	//Frozen bytes keep their value, whatever the game writes
	void SetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool isFrozen);
	void GetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool* out);
	void ClearFrozen();
	void RefreshFrozen(); //After a state is loaded: they keep their new values
	void UpdateFrozen(N64MemoryId id, uint32_t offset, uint8_t value); //The user has changed this byte

	//Animal Forest has a clock: 32 bytes, empty when the cartridge has none
	std::vector<uint8_t> GetClockData();
	void SetClockData(const std::vector<uint8_t>& data);

	void SetCheats(const std::vector<N64Core::Cheat>& cheats);

	void SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
}
