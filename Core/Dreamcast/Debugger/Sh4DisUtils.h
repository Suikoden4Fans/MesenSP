#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"

class DisassemblyInfo;
class EmuSettings;
struct EffectiveAddressInfo;
struct DreamcastSh4State;

//SH-4 (Dreamcast): the instructions of the SH-2 (see MD/Debugger/Sh2DisUtils.h), and many others
class Sh4DisUtils
{
public:
	//Flags of an instruction: some of them have two meanings, selected by two bits of FPSCR
	static constexpr uint8_t DoublePrecision = 0x01; //PR
	static constexpr uint8_t PairTransfer = 0x02; //SZ

	static uint8_t GetFlags(uint32_t fpscr) { return (fpscr & 0x80000 ? DoublePrecision : 0) | (fpscr & 0x100000 ? PairTransfer : 0); }
	static constexpr uint8_t GetOpSize() { return 2; }
	static bool IsPairTransferSwitch(uint16_t op) { return op == 0xF3FD; } //FSCHG
	static bool IsValid(uint16_t op);

	static string Disassemble(uint32_t pc, uint16_t op, uint8_t flags);
	static void GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, EmuSettings* settings);

	//The state's PC is the address of the instruction. The result is an address of the processor, with the 3 upper bits (cache).
	static EffectiveAddressInfo GetEffectiveAddress(uint16_t op, uint8_t flags, const DreamcastSh4State& state);
};
