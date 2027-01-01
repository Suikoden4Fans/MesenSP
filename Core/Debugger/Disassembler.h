#pragma once
#include "pch.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/DebugUtilities.h"

class IConsole;
class Debugger;
class LabelManager;
class CodeDataLogger;
class MemoryDumper;
class DisassemblySearch;
class EmuSettings;
struct SnesCpuState;
enum class CpuType : uint8_t;

//Allocates memory that is only used by the operating system when something is written to it: most of the bytes of the big memories
//never contain any instruction. The elements are filled with zeros, their constructor isn't called.
template<typename T>
struct ZeroPageAllocator
{
	using value_type = T;

	ZeroPageAllocator() = default;
	template<typename U> ZeroPageAllocator(const ZeroPageAllocator<U>&) {}

	T* allocate(size_t count)
	{
		void* memory = std::calloc(count, sizeof(T));
		if(!memory) {
			throw std::bad_alloc();
		}
		return (T*)memory;
	}

	void deallocate(T* memory, size_t) { std::free(memory); }

	template<typename U> void construct(U*) {}
	template<typename U, typename... Args> void construct(U* target, Args&&... args) { ::new((void*)target) U(std::forward<Args>(args)...); }

	bool operator==(const ZeroPageAllocator&) const { return true; }
	bool operator!=(const ZeroPageAllocator&) const { return false; }
};

struct DisassemblerSource
{
	vector<DisassemblyInfo, ZeroPageAllocator<DisassemblyInfo>> Cache;
	uint32_t Size = 0;

	//Set when most of the code is in RAM: it can change without InvalidateCache() (e.g. save states), compare it with the memory
	const uint8_t* Content = nullptr;
	uint32_t ContentXor = 0; //1 when the 2 bytes of each 16-bit word are swapped in this memory, 3: the 4 bytes of each 32-bit word

	bool IsOutdated(uint32_t address);
};

class Disassembler
{
private:
	friend class DisassemblySearch;

	IConsole* _console;
	EmuSettings* _settings;
	Debugger* _debugger;
	LabelManager* _labelManager;
	MemoryDumper* _memoryDumper;

	DisassemblerSource _sources[DebugUtilities::GetMemoryTypeCount()] = {};

	void InitSource(MemoryType type);
	DisassemblerSource& GetSource(MemoryType type);
	DisassemblyInfo GetCachedInstruction(AddressInfo& info);
	bool IsCached(DisassemblerSource& src, int32_t address, uint8_t cpuFlags);

	void GetLineData(DisassemblyResult& result, CpuType type, MemoryType memType, CodeLineData& data);
	int32_t GetMatchingRow(vector<DisassemblyResult>& rows, uint32_t address, bool returnFirstRow);
	vector<DisassemblyResult> Disassemble(CpuType cpuType, uint16_t bank);
	uint16_t GetMaxBank(CpuType cpuType);

public:
	Disassembler(IConsole* console, Debugger* debugger);

	uint32_t BuildCache(AddressInfo& addrInfo, uint8_t cpuFlags, CpuType type);
	void ResetPrgCache();
	void InvalidateCache(AddressInfo addrInfo, CpuType type);

	__forceinline DisassemblyInfo GetDisassemblyInfo(AddressInfo& info, uint32_t cpuAddress, uint8_t cpuFlags, CpuType type)
	{
		DisassemblyInfo disassemblyInfo;
		if(info.Address >= 0) {
			disassemblyInfo = GetCachedInstruction(info);
		}

		if(!disassemblyInfo.IsInitialized()) {
			disassemblyInfo.Initialize(cpuAddress, cpuFlags, type, DebugUtilities::GetCpuMemoryType(type), _memoryDumper);
		}
		return disassemblyInfo;
	}

	uint32_t GetDisassemblyOutput(CpuType type, uint32_t address, CodeLineData output[], uint32_t rowCount);
	int32_t GetDisassemblyRowAddress(CpuType type, uint32_t address, int32_t rowOffset);
};