#include "pch.h"
#include "Shared/RewindData.h"
#include "Shared/Emulator.h"
#include "Shared/SaveStateManager.h"
#include "Utilities/CompressionHelper.h"

vector<uint8_t> RewindBuffers::GetBuffer()
{
	std::lock_guard<std::mutex> lock(_mutex);
	vector<uint8_t> buffer;
	if(!_freeBuffers.empty()) {
		buffer = std::move(_freeBuffers.back());
		_freeBuffers.pop_back();
	}
	return buffer;
}

void RewindBuffers::ReleaseBuffer(vector<uint8_t>& buffer)
{
	if(_freeBuffers.size() < MaxFreeBuffers) {
		_freeBuffers.push_back(std::move(buffer));
	}
}

void RewindBuffers::AddBuffer(vector<uint8_t>& buffer)
{
	std::lock_guard<std::mutex> lock(_mutex);
	ReleaseBuffer(buffer);
}

uint32_t RewindBuffers::AddFullState(shared_ptr<vector<uint8_t>> data)
{
	std::lock_guard<std::mutex> lock(_mutex);
	ReplaceFullState(++_lastId, std::move(data));
	return _lastId;
}

void RewindBuffers::SetFullState(uint32_t id, shared_ptr<vector<uint8_t>> data)
{
	std::lock_guard<std::mutex> lock(_mutex);
	ReplaceFullState(id, std::move(data));
}

void RewindBuffers::ReplaceFullState(uint32_t id, shared_ptr<vector<uint8_t>> data)
{
	_fullState.swap(data);
	_fullStateId = id;
	if(data && data.use_count() == 1) {
		//Nothing uses the previous full state anymore (its compression can still be in progress otherwise)
		std::atomic_thread_fence(std::memory_order_acquire);
		ReleaseBuffer(*data);
	}
}

shared_ptr<vector<uint8_t>> RewindBuffers::GetFullState(uint32_t id)
{
	std::lock_guard<std::mutex> lock(_mutex);
	return id == _fullStateId ? _fullState : nullptr;
}

const vector<uint8_t>& RewindData::GetCompressedData()
{
	return _asyncSaveStateData.valid() ? _asyncSaveStateData.get() : _saveStateData;
}

uint32_t RewindData::GetStateSize()
{
	if(_asyncSaveStateData.valid() && _asyncSaveStateData.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
		//Not compressed yet - don't wait for it
		return 0;
	}
	return (uint32_t)GetCompressedData().size();
}

shared_ptr<vector<uint8_t>> RewindData::GetFullState()
{
	shared_ptr<vector<uint8_t>> data = _buffers->GetFullState(_fullStateId);
	if(!data) {
		//Keep the uncompressed data: the 30 states that use this one don't have to decompress it again
		data = std::make_shared<vector<uint8_t>>(_buffers->GetBuffer());
		const vector<uint8_t>& compressedData = GetCompressedData();
		if(!CompressionHelper::Decompress(compressedData.data(), compressedData.size(), *data)) {
			return nullptr;
		}
		_buffers->SetFullState(_fullStateId, data);
	}
	return data;
}

shared_ptr<vector<uint8_t>> RewindData::GetLastFullState(deque<RewindData>& prevStates, int32_t position)
{
	while(position >= 0 && position < prevStates.size()) {
		if(prevStates[position].IsFullState) {
			return prevStates[position].GetFullState();
		}
		position--;
	}
	return nullptr;
}

//Replaces the state by the blocks that aren't the same as in the full state (XOR), and 1 bit for each block of the state
void RewindData::GetChanges(vector<uint8_t>& data, const vector<uint8_t>& fullState)
{
	size_t blockCount = (data.size() + BlockSize - 1) / BlockSize;
	vector<uint8_t> changedBlocks((blockCount + 7) / 8);
	uint8_t* out = data.data();
	for(size_t i = 0; i < blockCount; i++) {
		size_t position = i * BlockSize;
		size_t size = std::min(BlockSize, data.size() - position);
		size_t commonSize = position < fullState.size() ? std::min(size, fullState.size() - position) : 0;
		const uint8_t* block = data.data() + position;
		const uint8_t* fullStateBlock = commonSize > 0 ? fullState.data() + position : nullptr;
		if(commonSize < size || memcmp(block, fullStateBlock, size) != 0) {
			for(size_t j = 0; j < commonSize; j++) {
				out[j] = block[j] ^ fullStateBlock[j];
			}
			memmove(out + commonSize, block + commonSize, size - commonSize);
			out += size;
			changedBlocks[i / 8] |= 1 << (i % 8);
		}
	}
	data.resize(out - data.data());
	data.insert(data.end(), changedBlocks.begin(), changedBlocks.end());
}

//Changes a copy of the full state into the original state
bool RewindData::ApplyChanges(vector<uint8_t>& data, const vector<uint8_t>& changes, uint32_t size)
{
	size_t blockCount = (size + BlockSize - 1) / BlockSize;
	size_t listSize = (blockCount + 7) / 8;
	if(changes.size() < listSize) {
		return false;
	}

	const uint8_t* change = changes.data();
	const uint8_t* changedBlocks = changes.data() + changes.size() - listSize;
	data.resize(size, 0);
	for(size_t i = 0; i < blockCount; i++) {
		if(changedBlocks[i / 8] & (1 << (i % 8))) {
			uint8_t* block = data.data() + i * BlockSize;
			size_t changedSize = std::min(BlockSize, data.size() - i * BlockSize);
			if((size_t)(changedBlocks - change) < changedSize) {
				return false;
			}
			for(size_t j = 0; j < changedSize; j++) {
				block[j] ^= change[j];
			}
			change += changedSize;
		}
	}
	return change == changedBlocks;
}

//Can be called by another thread. The parameters aren't references: the future of std::async() would keep the states in memory otherwise.
vector<uint8_t> RewindData::CompressState(shared_ptr<vector<uint8_t>> state, shared_ptr<vector<uint8_t>> fullState, shared_ptr<RewindBuffers> buffers)
{
	vector<uint8_t> compressedData;
	if(fullState) {
		uint32_t size = (uint32_t)state->size();
		compressedData.insert(compressedData.end(), (uint8_t*)&size, (uint8_t*)&size + sizeof(size));
		GetChanges(*state, *fullState);
	}
	CompressionHelper::Compress(state->data(), state->size(), 1, compressedData);
	if(fullState) {
		buffers->AddBuffer(*state);
	}
	return compressedData;
}

bool RewindData::GetUncompressedData(vector<uint8_t>& data, deque<RewindData>& prevStates, int32_t position)
{
	position = (position > 0 ? position : (int32_t)prevStates.size()) - 1;
	shared_ptr<vector<uint8_t>> fullState = IsFullState ? GetFullState() : GetLastFullState(prevStates, position);
	if(!fullState) {
		return false;
	}

	data = *fullState;
	if(IsFullState) {
		return true;
	}

	const vector<uint8_t>& compressedData = GetCompressedData();
	uint32_t size = 0;
	if(compressedData.size() < sizeof(size)) {
		return false;
	}
	memcpy(&size, compressedData.data(), sizeof(size));

	vector<uint8_t> changes = _buffers->GetBuffer();
	bool isValid = CompressionHelper::Decompress(compressedData.data() + sizeof(size), compressedData.size() - sizeof(size), changes) && ApplyChanges(data, changes, size);
	_buffers->AddBuffer(changes);
	return isValid;
}

void RewindData::GetStateData(stringstream& stateData, deque<RewindData>& prevStates, int32_t position)
{
	vector<uint8_t> data;
	if(GetUncompressedData(data, prevStates, position)) {
		stateData.write((char*)data.data(), data.size());
	}
}

void RewindData::LoadState(Emulator* emu, deque<RewindData>& prevStates, int32_t position, bool sendNotification)
{
	if(!_buffers) {
		return;
	}

	vector<uint8_t> data = _buffers->GetBuffer();
	if(GetUncompressedData(data, prevStates, position)) {
		emu->Deserialize(data, true, sendNotification);
	}
	_buffers->AddBuffer(data);
}

void RewindData::SaveState(Emulator* emu, deque<RewindData>& prevStates, shared_ptr<RewindBuffers> buffers, int32_t position)
{
	_buffers = buffers;
	shared_ptr<vector<uint8_t>> state = std::make_shared<vector<uint8_t>>(buffers->GetBuffer());
	emu->Serialize(*state, true);
	size_t stateSize = state->size();

	position = position > 0 ? position : (int32_t)prevStates.size();
	shared_ptr<vector<uint8_t>> fullState = (position % 30) != 0 ? GetLastFullState(prevStates, position - 1) : nullptr;
	IsFullState = !fullState;
	if(IsFullState) {
		_fullStateId = buffers->AddFullState(state);
	}

	if(stateSize >= AsyncCompressionSize) {
		_asyncSaveStateData = std::async(std::launch::async, CompressState, std::move(state), std::move(fullState), buffers).share();
	} else {
		_saveStateData = CompressState(std::move(state), std::move(fullState), buffers);
	}
	FrameCount = 0;
}
