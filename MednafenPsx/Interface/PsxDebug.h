#pragma once

//The debugger, the frozen memory and the memory viewer: what Mednafen's code calls (see patches/mesen.patch). The functions are in
//PsxDebug.inc, which is a part of psx.cpp.
namespace PsxDebug
{
	//The processor runs in its loop for the debugger: something needs its accesses or its instructions
	MDFN_HIDE extern bool hookCpu;
	//Something needs the accesses of the DMA
	MDFN_HIDE extern bool hookDma;
	MDFN_HIDE extern bool isVideoRamFrozen;
	MDFN_HIDE extern bool isSoundRamFrozen;
	//A state was loaded while the frame was running: stop the processor's loop
	MDFN_HIDE extern bool isFrameAborted;

	//These return the value that is used. size: 1, 2, 3 or 4 bytes.
	uint32 ProcessRead(uint32 address, uint32 value, unsigned size);
	uint32 ProcessWrite(uint32 address, uint32 value, unsigned size);
	void ProcessDmaRead(uint32 address, uint32 value);
	uint32 ProcessDmaWrite(uint32 address, uint32 value);
	uint16 FilterSoundWrite(uint32 address, uint16 value);
	void RestoreVideoRam();

	//The clock of the processor after the debugger was called
	MDFN_IEN_PSX::pscpu_timestamp_t GetTimestamp(MDFN_IEN_PSX::pscpu_timestamp_t timestamp);
}
