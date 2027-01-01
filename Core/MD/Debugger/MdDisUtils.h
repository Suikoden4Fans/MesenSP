#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"

class LabelManager;
class EmuSettings;
class MemoryDumper;
class DisassemblyInfo;
struct EffectiveAddressInfo;
struct MdM68kState;

//Instructions of the 68000 for the debugger (Mega Drive, Sega CD, Saturn, arcade boards), with Motorola's syntax
class MdDisUtils
{
public:
	static void GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, LabelManager* labelManager, EmuSettings* settings);
	static EffectiveAddressInfo GetEffectiveAddress(DisassemblyInfo& info, MdM68kState& state);
	static uint8_t GetOpSize(uint16_t opCode);
	static uint8_t GetOpSize(uint32_t cpuAddress, MemoryType memType, MemoryDumper* memoryDumper);

	static bool IsJumpToSub(uint16_t opCode);
	static bool IsReturnInstruction(uint16_t opCode);
	static bool IsUnconditionalJump(uint16_t opCode);
	static bool IsConditionalJump(uint16_t opCode);
	static CdlFlags::CdlFlags GetOpFlags(uint16_t opCode, uint32_t pc, uint32_t prevPc, uint8_t prevOpSize);
};
