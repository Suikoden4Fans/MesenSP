#pragma once
#include "Shared/Emulator.h"
#include "Shared/RewindData.h"
#include "Shared/SaveStateManager.h"

// The states of the rewind function (RewindData): one state out of 30 is complete, the others only contain the blocks that changed
// since then, and big states are compressed by another thread. Each of them must give back exactly the data of Emulator::Serialize().
class RewindCheck
{
private:
	struct Hash
	{
		size_t Size;
		uint64_t Value;
		bool operator==(const Hash& o) const { return Size == o.Size && Value == o.Value; }
	};

	shared_ptr<RewindBuffers> _buffers = std::make_shared<RewindBuffers>();
	deque<RewindData> _history;
	vector<Hash> _expected;

	static Hash GetHash(const string& data)
	{
		uint64_t hash = 0xCBF29CE484222325;
		size_t i = 0;
		for(; i + 8 <= data.size(); i += 8) {
			uint64_t value;
			memcpy(&value, data.data() + i, 8);
			hash = (hash ^ value) * 0x100000001B3;
			hash ^= hash >> 32;
		}
		for(; i < data.size(); i++) {
			hash = (hash ^ (uint8_t)data[i]) * 0x100000001B3;
		}
		return { data.size(), hash };
	}

	bool CheckState(size_t index)
	{
		std::stringstream data;
		_history[index].GetStateData(data, _history, (int32_t)index);
		return GetHash(data.str()) == _expected[index];
	}

public:
	double MaxTime = 0; // Milliseconds that the emulation has to stop for a state

	void AddState(Emulator& emu)
	{
		std::stringstream data;
		emu.Serialize(data, true, 0);
		_expected.push_back(GetHash(data.str()));

		RewindData state;
		auto start = std::chrono::steady_clock::now();
		state.SaveState(&emu, _history, _buffers);
		MaxTime = std::max(MaxTime, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
		_history.push_back(state);
	}

	// Returns the number of the first state that is wrong, -1 when all of them are right
	int Check(Emulator& emu)
	{
		// Backwards like the rewind function, then in another order: the last complete state that was used stays decompressed
		vector<size_t> order;
		for(size_t i = _history.size(); i > 0; i--) {
			order.push_back(i - 1);
		}
		for(size_t i = 0; i < _history.size(); i++) {
			order.push_back((i * 37 + 11) % _history.size());
		}
		for(size_t index : order) {
			if(!CheckState(index)) {
				return (int)index;
			}
		}

		// Load some of them: the same result as Emulator::Deserialize()
		for(size_t i = 0; i < _history.size(); i += 17) {
			size_t index = _history.size() - 1 - i;
			std::stringstream state;
			_history[index].GetStateData(state, _history, (int32_t)index);
			state.seekg(0);
			emu.Deserialize(state, SaveStateManager::FileFormatVersion, true, std::nullopt, false);
			std::stringstream expected;
			emu.Serialize(expected, true, 0);

			_history[(index + 1) % _history.size()].LoadState(&emu, _history, (int32_t)((index + 1) % _history.size()), false);
			_history[index].LoadState(&emu, _history, (int32_t)index, false);
			std::stringstream data;
			emu.Serialize(data, true, 0);
			if(data.str() != expected.str()) {
				return (int)index;
			}
		}

		// More states after a part of the history was removed (the rewind function does this)
		size_t count = _history.size();
		_history.resize(count * 2 / 3);
		_expected.resize(_history.size());
		for(int i = 0; i < 3; i++) {
			AddState(emu);
			if(!CheckState(_history.size() - 1)) {
				return (int)_history.size() - 1;
			}
		}
		return -1;
	}
};
