//The debugger's side of the engine: frozen memory
#include <algorithm>
#include <cstring>
#include "N64Engine.h"
#include "N64Debug.h"

namespace N64Debug
{
	bool hookReads = false;
	bool hookWrites = false;
	bool isRamFrozen = false;
	bool isRspFrozen = false;
}

//In the order of the engine (see N64Engine::GetByteOrder), like the memories
struct FrozenMemory
{
	std::vector<uint8_t> Mask; //$FF for each frozen byte
	std::vector<uint8_t> Data;
	std::vector<uint32_t> Blocks; //Groups of 8 bytes with at least 1 frozen byte, sorted
	uint32_t Count = 0;
};

static FrozenMemory frozenRam;
static FrozenMemory frozenDmem;
static FrozenMemory frozenImem;

static FrozenMemory* GetFrozenMemory(N64MemoryId id)
{
	switch(id) {
		case N64MemoryId::WorkRam: return &frozenRam;
		case N64MemoryId::RspDmem: return &frozenDmem;
		case N64MemoryId::RspImem: return &frozenImem;
		default: return nullptr;
	}
}

static void UpdateHooks()
{
	N64Debug::isRamFrozen = frozenRam.Count > 0;
	N64Debug::isRspFrozen = frozenDmem.Count > 0 || frozenImem.Count > 0;
	N64Debug::hookWrites = N64Debug::isRamFrozen || N64Debug::isRspFrozen;
}

void N64Engine::SetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool isFrozen)
{
	uint32_t size;
	FrozenMemory* frozen = GetFrozenMemory(id);
	if(!frozen || !GetMemory(id, size) || offset >= size) {
		return;
	}
	count = std::min(count, size - offset);

	if(frozen->Mask.empty()) {
		if(!isFrozen) {
			return;
		}
		frozen->Mask.resize(size);
		frozen->Data.resize(size);
	}

	std::vector<uint8_t> values(isFrozen ? count : 0);
	if(isFrozen) {
		ReadMemory(id, offset, count, values.data());
	}
	for(uint32_t i = 0; i < count; i++) {
		const uint32_t position = (offset + i) ^ GetByteOrder(id);
		if((frozen->Mask[position] != 0) != isFrozen) {
			frozen->Mask[position] = isFrozen ? 0xFF : 0;
			frozen->Count += isFrozen ? 1 : -1;
			if(isFrozen) {
				frozen->Data[position] = values[i];
			}
		}
	}

	std::vector<uint32_t> changedBlocks;
	for(uint32_t i = offset & ~7u; i < offset + count; i += 8) {
		uint64_t mask;
		memcpy(&mask, frozen->Mask.data() + i, 8);
		if(mask) {
			changedBlocks.push_back(i);
		}
	}
	auto find = [&](uint32_t position) { return std::lower_bound(frozen->Blocks.begin(), frozen->Blocks.end(), position); };
	auto position = frozen->Blocks.erase(find(offset & ~7u), find(offset + count));
	frozen->Blocks.insert(position, changedBlocks.begin(), changedBlocks.end());
	UpdateHooks();
}

void N64Engine::GetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool* out)
{
	const FrozenMemory* frozen = GetFrozenMemory(id);
	for(uint32_t i = 0; i < count; i++) {
		out[i] = frozen && frozen->Count > 0 && offset + i < frozen->Mask.size() && frozen->Mask[(offset + i) ^ GetByteOrder(id)];
	}
}

void N64Engine::ClearFrozen()
{
	frozenRam = {};
	frozenDmem = {};
	frozenImem = {};
	UpdateHooks();
}

void N64Engine::RefreshFrozen()
{
	for(N64MemoryId id : { N64MemoryId::WorkRam, N64MemoryId::RspDmem, N64MemoryId::RspImem }) {
		FrozenMemory* frozen = GetFrozenMemory(id);
		for(uint32_t block : frozen->Blocks) {
			uint8_t data[8];
			ReadMemory(id, block, 8, data);
			for(uint32_t i = 0; i < 8; i++) {
				frozen->Data[(block + i) ^ GetByteOrder(id)] = data[i];
			}
		}
	}
}

void N64Engine::UpdateFrozen(N64MemoryId id, uint32_t offset, uint8_t value)
{
	FrozenMemory* frozen = GetFrozenMemory(id);
	if(frozen && frozen->Count > 0) {
		frozen->Data[offset ^ GetByteOrder(id)] = value;
	}
}

//The frozen bytes of a part of a memory get their values back
static void Restore(const FrozenMemory& frozen, N64MemoryId id, uint32_t start, uint32_t end)
{
	uint32_t size;
	uint8_t* memory = N64Engine::GetMemory(id, size);
	if(!memory) {
		return;
	}
	for(auto block = std::lower_bound(frozen.Blocks.begin(), frozen.Blocks.end(), start & ~7u); block != frozen.Blocks.end() && *block < end; block++) {
		uint64_t mask;
		uint64_t data;
		uint64_t current;
		memcpy(&mask, frozen.Mask.data() + *block, 8);
		memcpy(&data, frozen.Data.data() + *block, 8);
		memcpy(&current, memory + *block, 8);
		current = (current & ~mask) | (data & mask);
		memcpy(memory + *block, &current, 8);
	}
}

void N64Debug::RestoreRam(uint32_t address, uint32_t size)
{
	if(isRamFrozen) {
		Restore(frozenRam, N64MemoryId::WorkRam, address, address + size);
	}
}

void N64Debug::RestoreRam()
{
	RestoreRam(0, 0x800000);
}

void N64Debug::RestoreRsp()
{
	if(isRspFrozen) {
		Restore(frozenDmem, N64MemoryId::RspDmem, 0, 0x1000);
		Restore(frozenImem, N64MemoryId::RspImem, 0, 0x1000);
	}
}

uint64_t N64Debug::ProcessWrite(uint32_t address, uint32_t size, uint64_t value)
{
	if(isRamFrozen && address < frozenRam.Mask.size()) {
		for(uint32_t i = 0; i < size; i++) {
			const uint32_t position = (address + i) ^ 3;
			if(frozenRam.Mask[position]) {
				const uint32_t shift = (size - 1 - i) * 8;
				value = (value & ~(0xFFull << shift)) | ((uint64_t)frozenRam.Data[position] << shift);
			}
		}
	}
	return value;
}

void N64Debug::ProcessUncachedWrite(uint32_t address)
{
	if(address < 0x800000) {
		RestoreRam(address & ~127u, 256);
	} else if(address >= 0x04000000 && address < 0x04040000) {
		RestoreRsp();
	}
}
