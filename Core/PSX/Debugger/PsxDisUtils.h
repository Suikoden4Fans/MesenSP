#pragma once
#include "pch.h"

class DisassemblyInfo;
class LabelManager;
class EmuSettings;
struct EffectiveAddressInfo;
struct PsxCpuState;

//The processor of the PlayStation (R3000A), with its coprocessor for 3D calculations (GTE). All the instructions have 4 bytes. The one that
//follows a jump is always run (delay slot).
class PsxDisUtils
{
public:
	static constexpr uint8_t GetOpSize() { return 4; }

	//pc: address of the instruction, like games use it
	static string Disassemble(uint32_t pc, uint32_t op);
	static void GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, LabelManager* labelManager, EmuSettings* settings);

	//The result is an address of the debugger (see DebugUtilities::GetPsxPosition)
	static EffectiveAddressInfo GetEffectiveAddress(uint32_t op, const PsxCpuState& state);

	//The processor doesn't know this instruction
	static bool IsValid(uint32_t op);

	//Name of a register of the processor, or of its coprocessors (0: exceptions, 2: GTE)
	static const char* GetRegisterName(int reg);
	static string GetCop0Name(int reg);
	static const char* GetGteName(int reg, bool isControl);

	static bool IsJumpToSub(uint32_t op)
	{
		uint32_t type = op >> 26;
		return type == 0x03 || IsJumpAndLinkRegister(op) || (type == 0x01 && (op & 0x001E0000) == 0x00100000); //JAL, JALR, BLTZAL, BGEZAL
	}

	//JR RA
	static bool IsReturnInstruction(uint32_t op) { return (op & 0xFC1FFFFF) == 0x00000008 && ((op >> 21) & 0x1F) == 31; }

	//In the delay slot of the jump that ends the BIOS' exception handler
	static bool IsReturnFromException(uint32_t op) { return (op & 0xFE00003F) == 0x42000010; } //RFE

	static bool IsSystemCall(uint32_t op) { return (op & 0xFC00003E) == 0x0000000C; } //SYSCALL, BREAK

	static bool IsUnconditionalJump(uint32_t op)
	{
		uint32_t type = op >> 26;
		if(type == 0x04) {
			return ((op >> 21) & 0x1F) == ((op >> 16) & 0x1F); //BEQ with the same register
		} else if(type == 0x01) {
			return (op & 0x03E10000) == 0x00010000 && !IsJumpToSub(op); //BGEZ ZERO
		}
		return type == 0x02 || ((op & 0xFC00003F) == 0x00000008 && !IsReturnInstruction(op)); //J, JR
	}

	static bool IsConditionalJump(uint32_t op)
	{
		uint32_t type = op >> 26;
		return (type == 0x01 || (type >= 0x04 && type <= 0x07)) && !IsUnconditionalJump(op) && !IsJumpToSub(op); //BLTZ, BGEZ, BEQ, BNE, BLEZ, BGTZ
	}

private:
	static bool IsJumpAndLinkRegister(uint32_t op) { return (op & 0xFC00003F) == 0x00000009; }
	static string GetGteCommand(uint32_t op);

	//Jumps: the text without its last part, the target
	static string Disassemble(uint32_t pc, uint32_t op, int64_t& target);
};
