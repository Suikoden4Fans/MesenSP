#pragma once
#include "pch.h"
#include "Shared/CpuType.h"

class DisassemblyInfo;
class LabelManager;
class EmuSettings;
class N64Console;
struct BaseState;
struct EffectiveAddressInfo;

//Both processors of the Nintendo 64. The main one (VR4300) has the MIPS instructions with 64 bits. The RSP only has some of them, and its own
//ones for vectors. All the instructions have 4 bytes. The one that follows a jump is always run (delay slot), except when a "likely" branch
//(BEQL...) isn't taken.
class N64DisUtils
{
public:
	static constexpr uint8_t GetOpSize() { return 4; }

	//pc: address of the instruction, like games use it. RSP: $1000 to $1FFF.
	static string Disassemble(uint32_t pc, uint32_t op, CpuType cpuType);
	static void GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, LabelManager* labelManager, EmuSettings* settings);

	//The result is an address of the debugger (see DebugUtilities::GetN64Position)
	static EffectiveAddressInfo GetEffectiveAddress(uint32_t op, const BaseState& cpuState, CpuType cpuType, N64Console* console);

	//The processor doesn't know this instruction
	static bool IsValid(uint32_t op, CpuType cpuType);

	static const char* GetRegisterName(int reg);
	static string GetCop0Name(int reg, CpuType cpuType);

	static bool IsJumpToSub(uint32_t op, CpuType cpuType)
	{
		const uint32_t type = op >> 26;
		if(type == 0x01) {
			const uint32_t code = (op >> 16) & 0x1F;
			return code == 0x10 || code == 0x11 || (IsMainCpu(cpuType) && (code == 0x12 || code == 0x13)); //BLTZAL, BGEZAL, BLTZALL, BGEZALL
		}
		return type == 0x03 || (op & 0xFC00003F) == 0x00000009; //JAL, JALR
	}

	//BLTZALL, BGEZALL
	static bool IsLikelyJumpToSub(uint32_t op, CpuType cpuType)
	{
		return IsMainCpu(cpuType) && (op >> 26) == 0x01 && ((op >> 17) & 0x0F) == 0x09;
	}

	//JR RA
	static bool IsReturnInstruction(uint32_t op) { return (op & 0xFC00003F) == 0x00000008 && ((op >> 21) & 0x1F) == 31; }

	//ERET: this one doesn't have a delay slot
	static bool IsReturnFromException(uint32_t op, CpuType cpuType) { return IsMainCpu(cpuType) && (op & 0xFE00003F) == 0x42000018; }

	static bool IsSystemCall(uint32_t op, CpuType cpuType) { return IsMainCpu(cpuType) && (op & 0xFC00003E) == 0x0000000C; } //SYSCALL, BREAK

	static bool IsUnconditionalJump(uint32_t op, CpuType cpuType)
	{
		const uint32_t type = op >> 26;
		if(type == 0x04 || (type == 0x14 && IsMainCpu(cpuType))) {
			return ((op >> 21) & 0x1F) == ((op >> 16) & 0x1F); //BEQ and BEQL with the same register
		} else if(type == 0x01) {
			return (op & 0x03FF0000) == 0x00010000; //BGEZ ZERO
		}
		return type == 0x02 || ((op & 0xFC00003F) == 0x00000008 && !IsReturnInstruction(op)); //J, JR
	}

	static bool IsConditionalJump(uint32_t op, CpuType cpuType)
	{
		const uint32_t type = op >> 26;
		if(IsUnconditionalJump(op, cpuType)) {
			return false;
		} else if(type == 0x01) {
			const uint32_t code = (op >> 16) & 0x1F;
			return code < (IsMainCpu(cpuType) ? 4u : 2u); //BLTZ, BGEZ, BLTZL, BGEZL
		} else if(IsMainCpu(cpuType) && ((type >= 0x14 && type <= 0x17) || (op & 0xFFE00000) == 0x45000000)) {
			return true; //BEQL, BNEL, BLEZL, BGTZL, BC1F, BC1T, BC1FL, BC1TL
		}
		return type >= 0x04 && type <= 0x07; //BEQ, BNE, BLEZ, BGTZ
	}

	//All of them have a delay slot
	static bool IsJump(uint32_t op, CpuType cpuType)
	{
		return IsUnconditionalJump(op, cpuType) || IsConditionalJump(op, cpuType) || IsJumpToSub(op, cpuType) || IsReturnInstruction(op);
	}

private:
	static constexpr bool IsMainCpu(CpuType cpuType) { return cpuType == CpuType::N64; }
};
