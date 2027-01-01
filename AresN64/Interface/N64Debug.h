#pragma once
#include <cstdint>

//The debugger and the frozen memory: what ares' code calls (see patches/mesen.patch). The functions are in N64Debug.cpp.
//Addresses are physical ones.
namespace N64Debug
{
	//The recompiler makes other blocks when one of these changes: without them, the blocks use the processor's cache directly
	extern bool hookReads;
	extern bool hookWrites;

	extern bool isRamFrozen;
	extern bool isRspFrozen;

	//Returns the value that is really written
	uint64_t ProcessWrite(uint32_t address, uint32_t size, uint64_t value);
	//After a write without the cache: these can change more bytes (the RSP's memories, the modes of the MI...)
	void ProcessUncachedWrite(uint32_t address);

	//Something else than the processor has written here
	void RestoreRam(uint32_t address, uint32_t size);
	void RestoreRam();
	void RestoreRsp();
}
