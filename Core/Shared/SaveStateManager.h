#pragma once
#include "pch.h"
#include <future>

class Emulator;
struct RenderedFrame;
enum class ConsoleType;

class SaveStateManager
{
private:
	static constexpr uint32_t MaxIndex = 10;

	//Automatic save states of this size or more are compressed and written by another thread
	static constexpr size_t BigStateSize = 0x200000;

	struct StateHeader
	{
		uint32_t EmuVersion = 0;
		ConsoleType Console = {};
		string RomName;

		vector<uint8_t> Picture;
		uint32_t Width = 0;
		uint32_t Height = 0;
		uint32_t Scale = 0;
	};

	atomic<uint32_t> _lastIndex;
	Emulator* _emu;
	std::future<void> _autoSave;

	string GetStateFilepath(int stateIndex);
	StateHeader GetHeader();
	static void WriteHeader(ostream& stream, const StateHeader& header);
	static void WriteAutoSaveState(string filepath, StateHeader header, vector<uint8_t> state);
	bool GetVideoData(vector<uint8_t>& out, RenderedFrame& frame, istream& stream);

	static void WriteValue(ostream& stream, uint32_t value);
	uint32_t ReadValue(istream& stream);

public:
	static constexpr uint32_t FileFormatVersion = 4;
	static constexpr uint32_t MinimumSupportedVersion = 3;
	static constexpr uint32_t AutoSaveStateIndex = 11;

	SaveStateManager(Emulator* emu);

	void SaveState();
	bool LoadState();

	void GetSaveStateHeader(ostream& stream);

	void SaveState(ostream& stream, bool compress = true);
	bool SaveState(string filepath, bool showSuccessMessage = true, bool compress = true);
	void SaveState(int stateIndex, bool displayMessage = true);
	void AutoSaveState();
	bool LoadState(istream& stream);
	bool LoadState(string filepath, bool showSuccessMessage = true);
	bool LoadState(int stateIndex);

	void SaveRecentGame(string romName, string romPath, string patchPath);
	void LoadRecentGame(string filename, bool resetGame);

	int32_t GetSaveStatePreview(string saveStatePath, uint8_t* pngData);

	void SelectSaveSlot(int slotIndex);
	void MoveToNextSlot();
	void MoveToPreviousSlot();
};