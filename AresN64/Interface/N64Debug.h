#pragma once
#include <cstdint>

//The debugger and the frozen memory: what ares' code calls (see patches/mesen.patch). Addresses are physical ones.
namespace N64Debug
{
	//The recompiler makes other blocks when one of these changes: without them, the blocks use the processor's cache directly
	extern bool hookReads;
	extern bool hookWrites;

	//---- Frozen memory and accesses (N64Debug.cpp) ----

	//Return the value that the processor gets, and the one that is really written
	uint64_t ProcessRead(uint32_t address, uint32_t size, uint64_t value);
	uint64_t ProcessWrite(uint32_t address, uint32_t size, uint64_t value);
	//After a write without the cache: these can change more bytes (the RSP's memories, the modes of the MI...)
	void ProcessUncachedWrite(uint32_t address);

	//Before something else than the processor copies this part of a memory, and after it has written there
	void ProcessDmaRead(uint32_t address, uint32_t size);
	void RestoreRam(uint32_t address, uint32_t size);
	void RestoreRsp();
	//The RSP's side of these copies
	void ProcessRspDma(bool isImem, uint32_t address, uint32_t size, bool isWrite);

	//---- Instructions (N64DebugRun.cpp) ----

	//The debugger sees the instructions before they run: this needs the interpreters instead of the recompilers
	extern bool isProcessorHooked;
	extern bool isRspHooked;

	//Take the place of ares' loops
	void RunProcessor();
	void RunRsp();
	void ProcessException(bool isInterrupt);
}
