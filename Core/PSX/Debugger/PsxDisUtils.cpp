#include "pch.h"
#include "PSX/Debugger/PsxDisUtils.h"
#include "PSX/PsxTypes.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/LabelManager.h"
#include "Shared/EmuSettings.h"
#include "Utilities/HexUtilities.h"

static constexpr const char* registerNames[32] = {
	"ZERO",
	"AT",
	"V0",
	"V1",
	"A0",
	"A1",
	"A2",
	"A3",
	"T0",
	"T1",
	"T2",
	"T3",
	"T4",
	"T5",
	"T6",
	"T7",
	"S0",
	"S1",
	"S2",
	"S3",
	"S4",
	"S5",
	"S6",
	"S7",
	"T8",
	"T9",
	"K0",
	"K1",
	"GP",
	"SP",
	"FP",
	"RA"
};

static constexpr const char* gteDataNames[32] = {
	"VXY0",
	"VZ0",
	"VXY1",
	"VZ1",
	"VXY2",
	"VZ2",
	"RGBC",
	"OTZ",
	"IR0",
	"IR1",
	"IR2",
	"IR3",
	"SXY0",
	"SXY1",
	"SXY2",
	"SXYP",
	"SZ0",
	"SZ1",
	"SZ2",
	"SZ3",
	"RGB0",
	"RGB1",
	"RGB2",
	"RES1",
	"MAC0",
	"MAC1",
	"MAC2",
	"MAC3",
	"IRGB",
	"ORGB",
	"LZCS",
	"LZCR"
};

static constexpr const char* gteControlNames[32] = {
	"R11R12",
	"R13R21",
	"R22R23",
	"R31R32",
	"R33",
	"TRX",
	"TRY",
	"TRZ",
	"L11L12",
	"L13L21",
	"L22L23",
	"L31L32",
	"L33",
	"RBK",
	"GBK",
	"BBK",
	"LR1LR2",
	"LR3LG1",
	"LG2LG3",
	"LB1LB2",
	"LB3",
	"RFC",
	"GFC",
	"BFC",
	"OFX",
	"OFY",
	"H",
	"DQA",
	"DQB",
	"ZSF3",
	"ZSF4",
	"FLAG"
};

const char* PsxDisUtils::GetRegisterName(int reg)
{
	return registerNames[reg & 0x1F];
}

string PsxDisUtils::GetCop0Name(int reg)
{
	switch(reg) {
		case 3: return "BPC";
		case 5: return "BDA";
		case 6: return "TAR";
		case 7: return "DCIC";
		case 8: return "BADA";
		case 9: return "BDAM";
		case 11: return "BPCM";
		case 12: return "SR";
		case 13: return "CAUSE";
		case 14: return "EPC";
		case 15: return "PRID";
		default: return "C0R" + std::to_string(reg);
	}
}

const char* PsxDisUtils::GetGteName(int reg, bool isControl)
{
	return isControl ? gteControlNames[reg & 0x1F] : gteDataNames[reg & 0x1F];
}

static string GetNumber(uint32_t value)
{
	return value < 0x10 ? string(1, "0123456789ABCDEF"[value]) : (value < 0x10000 ? HexUtilities::ToHex((uint16_t)value) : HexUtilities::ToHex(value));
}

static string GetImmediate(uint32_t value)
{
	string text = GetNumber(value);
	//4 digits only when they are needed
	if(text.size() == 4 && text[0] == '0' && text[1] == '0') {
		text = text.substr(2);
	}
	return "#$" + text;
}

static string GetSignedImmediate(int32_t value)
{
	return value < 0 ? "-" + GetImmediate((uint32_t)-value) : GetImmediate((uint32_t)value);
}

string PsxDisUtils::GetGteCommand(uint32_t op)
{
	//Options that a command usually has. Only the other ones are shown, except for the commands that are often used in two ways.
	enum Options
	{
		None = 0,
		Sf = 1, //The results are divided by 4096
		Lm = 2, //Negative results are changed to 0
		NoOptions = 8
	};

	struct Command
	{
		uint8_t Id;
		uint8_t Options;
		const char* Name;
	};

	static constexpr Command commands[] = {
		{ 0x01, Sf, "RTPS" },
		{ 0x06, NoOptions, "NCLIP" },
		{ 0x0C, None, "OP" },
		{ 0x10, Sf, "DPCS" },
		{ 0x11, Sf, "INTPL" },
		{ 0x12, None, "MVMVA" },
		{ 0x13, Sf | Lm, "NCDS" },
		{ 0x14, Sf | Lm, "CDP" },
		{ 0x16, Sf | Lm, "NCDT" },
		{ 0x1B, Sf | Lm, "NCCS" },
		{ 0x1C, Sf | Lm, "CC" },
		{ 0x1E, Sf | Lm, "NCS" },
		{ 0x20, Sf | Lm, "NCT" },
		{ 0x28, Lm, "SQR" },
		{ 0x29, Sf, "DCPL" },
		{ 0x2A, Sf, "DPCT" },
		{ 0x2D, NoOptions, "AVSZ3" },
		{ 0x2E, NoOptions, "AVSZ4" },
		{ 0x30, Sf, "RTPT" },
		{ 0x3D, None, "GPF" },
		{ 0x3E, None, "GPL" },
		{ 0x3F, Sf | Lm, "NCCT" },
	};

	for(const Command& command : commands) {
		if(command.Id != (op & 0x3F)) {
			continue;
		}

		vector<string> options;
		if(command.Id == 0x12) {
			//Matrix * vector + vector
			static constexpr const char* matrices[] = { "RT", "LLM", "LCM", "MX3" };
			static constexpr const char* vectors[] = { "V0", "V1", "V2", "IR" };
			static constexpr const char* additions[] = { "TR", "BK", "FC", "NONE" };
			options.push_back(matrices[(op >> 17) & 0x03]);
			options.push_back(vectors[(op >> 15) & 0x03]);
			options.push_back(additions[(op >> 13) & 0x03]);
		}

		if(!(command.Options & NoOptions)) {
			bool sf = (op & 0x80000) != 0;
			bool lm = (op & 0x400) != 0;
			if(sf != ((command.Options & Sf) != 0)) {
				options.push_back(sf ? "SF" : "NOSF");
			}
			if(lm != ((command.Options & Lm) != 0)) {
				options.push_back(lm ? "LM" : "NOLM");
			}
		}

		string text = command.Name;
		for(size_t i = 0; i < options.size(); i++) {
			text += (i == 0 ? " " : ", ") + options[i];
		}
		return text;
	}
	return "COP2 " + GetImmediate(op & 0x1FFFFFF);
}

string PsxDisUtils::Disassemble(uint32_t pc, uint32_t op, int64_t& target)
{
	target = -1;
	const char* rs = registerNames[(op >> 21) & 0x1F];
	const char* rt = registerNames[(op >> 16) & 0x1F];
	const char* rd = registerNames[(op >> 11) & 0x1F];
	bool isRsZero = ((op >> 21) & 0x1F) == 0;
	bool isRtZero = ((op >> 16) & 0x1F) == 0;
	uint32_t imm = op & 0xFFFF;
	int32_t signedImm = (int16_t)imm;

	auto threeRegisters = [&](const char* name) { return string(name) + " " + rd + ", " + rs + ", " + rt; };
	auto shift = [&](const char* name) { return string(name) + " " + rd + ", " + rt + ", #" + std::to_string((op >> 6) & 0x1F); };
	auto variableShift = [&](const char* name) { return string(name) + " " + rd + ", " + rt + ", " + rs; };
	auto twoRegisters = [](const char* name, const string& first, const string& second) { return string(name) + " " + first + ", " + second; };
	auto oneRegister = [](const char* name, const char* reg) { return string(name) + " " + reg; };
	auto memory = [&](const char* name, const char* reg) {
		return string(name) + " " + reg + ", " + (signedImm ? GetSignedImmediate(signedImm) : "") + "(" + rs + ")";
	};
	auto branch = [&](const char* name, std::initializer_list<const char*> regs) {
		target = pc + 4 + (uint32_t)(signedImm * 4);
		string text = name;
		text += " ";
		for(const char* reg : regs) {
			text += string(reg) + ", ";
		}
		return text;
	};
	auto jump = [&](const char* name) {
		target = ((pc + 4) & 0xF0000000) | ((op & 0x3FFFFFF) << 2);
		return string(name) + " ";
	};

	switch(op >> 26) {
		case 0x00:
			switch(op & 0x3F) {
				case 0x00: return op == 0 ? "NOP" : shift("SLL");
				case 0x02: return shift("SRL");
				case 0x03: return shift("SRA");
				case 0x04: return variableShift("SLLV");
				case 0x06: return variableShift("SRLV");
				case 0x07: return variableShift("SRAV");
				case 0x08: return oneRegister("JR", rs);
				case 0x09: return ((op >> 11) & 0x1F) == 31 ? oneRegister("JALR", rs) : twoRegisters("JALR", rd, rs);
				case 0x0C: return ((op >> 6) & 0xFFFFF) ? "SYSCALL " + GetImmediate((op >> 6) & 0xFFFFF) : "SYSCALL";
				case 0x0D: return ((op >> 6) & 0xFFFFF) ? "BREAK " + GetImmediate((op >> 6) & 0xFFFFF) : "BREAK";
				case 0x10: return oneRegister("MFHI", rd);
				case 0x11: return oneRegister("MTHI", rs);
				case 0x12: return oneRegister("MFLO", rd);
				case 0x13: return oneRegister("MTLO", rs);
				case 0x18: return twoRegisters("MULT", rs, rt);
				case 0x19: return twoRegisters("MULTU", rs, rt);
				case 0x1A: return twoRegisters("DIV", rs, rt);
				case 0x1B: return twoRegisters("DIVU", rs, rt);
				case 0x20: return threeRegisters("ADD");
				case 0x21: return isRtZero ? twoRegisters("MOVE", rd, rs) : threeRegisters("ADDU");
				case 0x22: return isRsZero ? twoRegisters("NEG", rd, rt) : threeRegisters("SUB");
				case 0x23: return isRsZero ? twoRegisters("NEGU", rd, rt) : threeRegisters("SUBU");
				case 0x24: return threeRegisters("AND");
				case 0x25: return isRtZero ? twoRegisters("MOVE", rd, rs) : threeRegisters("OR");
				case 0x26: return threeRegisters("XOR");
				case 0x27: return isRtZero ? twoRegisters("NOT", rd, rs) : threeRegisters("NOR");
				case 0x2A: return threeRegisters("SLT");
				case 0x2B: return threeRegisters("SLTU");
			}
			break;

		case 0x01: {
			//The processor only looks at some of the bits
			bool isLink = (op & 0x001E0000) == 0x00100000;
			if(op & 0x00010000) {
				if(isRsZero) {
					return branch(isLink ? "BAL" : "B", {}); //Always true
				}
				return branch(isLink ? "BGEZAL" : "BGEZ", { rs });
			}
			return branch(isLink ? "BLTZAL" : "BLTZ", { rs });
		}

		case 0x02: return jump("J");
		case 0x03: return jump("JAL");
		case 0x04:
			if(IsUnconditionalJump(op)) {
				return branch("B", {});
			}
			return isRtZero ? branch("BEQZ", { rs }) : branch("BEQ", { rs, rt });
		case 0x05: return isRtZero ? branch("BNEZ", { rs }) : branch("BNE", { rs, rt });
		case 0x06: return branch("BLEZ", { rs });
		case 0x07: return branch("BGTZ", { rs });

		case 0x08: return string("ADDI ") + rt + ", " + rs + ", " + GetSignedImmediate(signedImm);
		case 0x09: return isRsZero ? twoRegisters("LI", rt, GetSignedImmediate(signedImm)) : string("ADDIU ") + rt + ", " + rs + ", " + GetSignedImmediate(signedImm);
		case 0x0A: return string("SLTI ") + rt + ", " + rs + ", " + GetSignedImmediate(signedImm);
		case 0x0B: return string("SLTIU ") + rt + ", " + rs + ", " + GetSignedImmediate(signedImm);
		case 0x0C: return string("ANDI ") + rt + ", " + rs + ", " + GetImmediate(imm);
		case 0x0D: return isRsZero ? twoRegisters("LI", rt, GetImmediate(imm)) : string("ORI ") + rt + ", " + rs + ", " + GetImmediate(imm);
		case 0x0E: return string("XORI ") + rt + ", " + rs + ", " + GetImmediate(imm);
		case 0x0F: return twoRegisters("LUI", rt, "#$" + HexUtilities::ToHex((uint16_t)imm));

		case 0x10:
			if(IsReturnFromException(op)) {
				return "RFE";
			}
			switch((op >> 21) & 0x1F) {
				case 0x00: return twoRegisters("MFC0", rt, GetCop0Name((op >> 11) & 0x1F));
				case 0x04: return twoRegisters("MTC0", rt, GetCop0Name((op >> 11) & 0x1F));
			}
			break;

		case 0x12:
			if(op & 0x02000000) {
				return GetGteCommand(op);
			}
			switch((op >> 21) & 0x1F) {
				case 0x00: return twoRegisters("MFC2", rt, gteDataNames[(op >> 11) & 0x1F]);
				case 0x02: return twoRegisters("CFC2", rt, gteControlNames[(op >> 11) & 0x1F]);
				case 0x04: return twoRegisters("MTC2", rt, gteDataNames[(op >> 11) & 0x1F]);
				case 0x06: return twoRegisters("CTC2", rt, gteControlNames[(op >> 11) & 0x1F]);
			}
			break;

		case 0x20: return memory("LB", rt);
		case 0x21: return memory("LH", rt);
		case 0x22: return memory("LWL", rt);
		case 0x23: return memory("LW", rt);
		case 0x24: return memory("LBU", rt);
		case 0x25: return memory("LHU", rt);
		case 0x26: return memory("LWR", rt);
		case 0x28: return memory("SB", rt);
		case 0x29: return memory("SH", rt);
		case 0x2A: return memory("SWL", rt);
		case 0x2B: return memory("SW", rt);
		case 0x2E: return memory("SWR", rt);
		case 0x32: return memory("LWC2", gteDataNames[(op >> 16) & 0x1F]);
		case 0x3A: return memory("SWC2", gteDataNames[(op >> 16) & 0x1F]);
	}
	return ".word $" + HexUtilities::ToHex(op);
}

string PsxDisUtils::Disassemble(uint32_t pc, uint32_t op)
{
	int64_t target;
	string text = Disassemble(pc, op, target);
	return target >= 0 ? text + "$" + HexUtilities::ToHex((uint32_t)target) : text;
}

bool PsxDisUtils::IsValid(uint32_t op)
{
	return Disassemble(0, op)[0] != '.';
}

void PsxDisUtils::GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, LabelManager* labelManager, EmuSettings* settings)
{
	uint8_t* byteCode = info.GetByteCode();
	uint32_t op = byteCode[0] | (byteCode[1] << 8) | (byteCode[2] << 16) | ((uint32_t)byteCode[3] << 24);
	int64_t target;
	string text = Disassemble(DebugUtilities::GetPsxAddress(memoryAddr), op, target);
	if(settings->GetDebugConfig().UseLowerCaseDisassembly) {
		std::transform(text.begin(), text.end(), text.begin(), ::tolower);
	}
	out += text;

	if(target >= 0) {
		uint32_t position = DebugUtilities::GetPsxPosition((uint32_t)target);
		AddressInfo address = { (int32_t)position, MemoryType::PsxMemory };
		string label = labelManager && position < DebugUtilities::PsxMemorySize ? labelManager->GetLabel(address) : "";
		out += label.empty() ? "$" + HexUtilities::ToHex((uint32_t)target) : label;
	}
}

EffectiveAddressInfo PsxDisUtils::GetEffectiveAddress(uint32_t op, const PsxCpuState& state)
{
	uint32_t type = op >> 26;
	uint8_t size;
	switch(type) {
		case 0x20:
		case 0x24:
		case 0x28: size = 1; break;

		case 0x21:
		case 0x25:
		case 0x29: size = 2; break;

		case 0x22:
		case 0x23:
		case 0x26:
		case 0x2A:
		case 0x2B:
		case 0x2E:
		case 0x32:
		case 0x3A: size = 4; break;

		default: return {};
	}

	uint32_t position = DebugUtilities::GetPsxPosition(state.R[(op >> 21) & 0x1F] + (uint32_t)(int32_t)(int16_t)(op & 0xFFFF));
	bool isCacheIsolated = (state.SR & 0x00010000) != 0; //The BIOS clears the instruction cache like this: the memory isn't used
	if(position >= DebugUtilities::PsxMemorySize || isCacheIsolated) {
		return {};
	}
	if(type == 0x22 || type == 0x26 || type == 0x2A || type == 0x2E) {
		position &= ~3; //LWL, LWR, SWL, SWR: a part of this value
	}
	if(position >= DebugUtilities::PsxHardwarePosition + 0x400 && position < DebugUtilities::PsxBiosPosition) {
		//The debugger can't read the console's registers
		return { position, 0 };
	}
	return { position, size };
}
