#pragma once
#include "pch.h"
#include <deque>
#include <future>
#include <mutex>
#include "Shared/BaseControlDevice.h"

class Emulator;

//Memory that is shared by all the states of the rewind function
class RewindBuffers
{
private:
	static constexpr size_t MaxFreeBuffers = 2;

	std::mutex _mutex;
	vector<vector<uint8_t>> _freeBuffers;

	uint32_t _lastId = 0;
	uint32_t _fullStateId = 0;
	shared_ptr<vector<uint8_t>> _fullState;

	void ReleaseBuffer(vector<uint8_t>& buffer);
	void ReplaceFullState(uint32_t id, shared_ptr<vector<uint8_t>> data);

public:
	//Buffers are used again for the next states: the biggest ones (Sega Dreamcast: 26 MB) would need much more time otherwise,
	//because Windows and Linux give new memory in small pages that are filled with 0 first (this took 50 ms in Windows)
	vector<uint8_t> GetBuffer();
	void AddBuffer(vector<uint8_t>& buffer);

	//Only one state is kept without compression: the last full state that was used, which the states after it are compared with
	uint32_t AddFullState(shared_ptr<vector<uint8_t>> data);
	void SetFullState(uint32_t id, shared_ptr<vector<uint8_t>> data);
	shared_ptr<vector<uint8_t>> GetFullState(uint32_t id);
};

class RewindData
{
private:
	//Bigger states (e.g. the Nintendo DS's: 6.6 MB) are compressed by another thread, which avoids stopping the
	//emulation for the duration of 1 or 2 frames each time
	static constexpr size_t AsyncCompressionSize = 0x200000;

	//Other states only contain the blocks of this size that aren't the same as in the last full state
	static constexpr size_t BlockSize = 0x400;

	shared_ptr<RewindBuffers> _buffers;
	uint32_t _fullStateId = 0;

	vector<uint8_t> _saveStateData;
	std::shared_future<vector<uint8_t>> _asyncSaveStateData;

	const vector<uint8_t>& GetCompressedData();
	shared_ptr<vector<uint8_t>> GetFullState();
	shared_ptr<vector<uint8_t>> GetLastFullState(deque<RewindData>& prevStates, int32_t position);

	static void GetChanges(vector<uint8_t>& data, const vector<uint8_t>& fullState);
	static bool ApplyChanges(vector<uint8_t>& data, const vector<uint8_t>& changes, uint32_t size);
	static vector<uint8_t> CompressState(shared_ptr<vector<uint8_t>> state, shared_ptr<vector<uint8_t>> fullState, shared_ptr<RewindBuffers> buffers);
	bool GetUncompressedData(vector<uint8_t>& data, deque<RewindData>& prevStates, int32_t position);

public:
	std::deque<ControlDeviceState> InputLogs[BaseControlDevice::PortCount];
	int32_t FrameCount = 0;
	bool EndOfSegment = false;
	bool IsFullState = false;

	void GetStateData(stringstream& stateData, deque<RewindData>& prevStates, int32_t position);
	uint32_t GetStateSize();

	void LoadState(Emulator* emu, deque<RewindData>& prevStates, int32_t position = -1, bool sendNotification = true);
	void SaveState(Emulator* emu, deque<RewindData>& prevStates, shared_ptr<RewindBuffers> buffers, int32_t position = -1);
};
