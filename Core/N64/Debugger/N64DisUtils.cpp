#include "pch.h"
#include "N64/Debugger/N64DisUtils.h"
#include "N64/N64Console.h"
#include "N64/N64Types.h"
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

static constexpr const char* cop0Names[32] = {
	"INDEX",
	"RANDOM",
	"ENTRYLO0",
	"ENTRYLO1",
	"CONTEXT",
	"PAGEMASK",
	"WIRED",
	nullptr,
	"BADVADDR",
	"COUNT",
	"ENTRYHI",
	"COMPARE",
	"SR",
	"CAUSE",
	"EPC",
	"PRID",
	"CONFIG",
	"LLADDR",
	"WATCHLO",
	"WATCHHI",
	"XCONTEXT",
	nullptr,
	nullptr,
	nullptr,
	nullptr,
	nullptr,
	"PERR",
	"CACHEERR",
	"TAGLO",
	"TAGHI",
	"ERROREPC",
	nullptr
};

//Registers of the RSP and of the RDP that the RSP's program can use
static constexpr const char* rspCop0Names[16] = {
	"SP_MEM_ADDR",
	"SP_DRAM_ADDR",
	"SP_RD_LEN",
	"SP_WR_LEN",
	"SP_STATUS",
	"SP_DMA_FULL",
	"SP_DMA_BUSY",
	"SP_SEMAPHORE",
	"DPC_START",
	"DPC_END",
	"DPC_CURRENT",
	"DPC_STATUS",
	"DPC_CLOCK",
	"DPC_BUFBUSY",
	"DPC_PIPEBUSY",
	"DPC_TMEM"
};

const char* N64DisUtils::GetRegisterName(int reg)
{
	return registerNames[reg & 0x1F];
}

string N64DisUtils::GetCop0Name(int reg, CpuType cpuType)
{
	reg &= 0x1F;
	if(IsMainCpu(cpuType)) {
		return cop0Names[reg] ? cop0Names[reg] : "C0R" + std::to_string(reg);
	}
	return rspCop0Names[reg & 0x0F];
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

namespace
{
	//Makes the text of one instruction. Jumps: without their last part, the target.
	class N64Disassembler
	{
	private:
		const uint32_t _pc;
		const uint32_t _op;

		const char* const _rs;
		const char* const _rt;
		const char* const _rd;
		const uint32_t _imm;
		const int32_t _signedImm;

		uint32_t Bits(int first, int count) const { return (_op >> first) & ((1 << count) - 1); }
		bool IsRsZero() const { return Bits(21, 5) == 0; }
		bool IsRtZero() const { return Bits(16, 5) == 0; }

		static string Fpr(uint32_t reg) { return "F" + std::to_string(reg); }
		static string Vector(uint32_t reg) { return (reg < 10 ? "V0" : "V") + std::to_string(reg); } //(V0 and V1 are registers of the other type)

		static string Join(const string& name, std::initializer_list<string> parts)
		{
			string text = name;
			const char* separator = " ";
			for(const string& part : parts) {
				text += separator + part;
				separator = ", ";
			}
			return text;
		}

		string ThreeRegisters(const char* name) const { return Join(name, { _rd, _rs, _rt }); }
		string Shift(const char* name, uint32_t extra = 0) const { return Join(name, { _rd, _rt, "#" + std::to_string(Bits(6, 5) + extra) }); }
		string VariableShift(const char* name) const { return Join(name, { _rd, _rt, _rs }); }
		string SignedOperation(const char* name) const { return Join(name, { _rt, _rs, GetSignedImmediate(_signedImm) }); }
		string LogicOperation(const char* name) const { return Join(name, { _rt, _rs, GetImmediate(_imm) }); }

		string Memory(const char* name, const string& reg, int32_t offset) const
		{
			return Join(name, { reg, (offset ? GetSignedImmediate(offset) : "") + "(" + _rs + ")" });
		}
		string Memory(const char* name, const string& reg) const { return Memory(name, reg, _signedImm); }

		string WithCode(const char* name, uint32_t code) const { return code ? Join(name, { GetImmediate(code) }) : name; }

		string Branch(const char* name, std::initializer_list<string> parts)
		{
			Target = _pc + 4 + (uint32_t)(_signedImm * 4);
			return Join(name, parts) + (parts.size() > 0 ? ", " : " ");
		}

		string Jump(const char* name)
		{
			Target = ((_pc + 4) & 0xF0000000) | (Bits(0, 26) << 2);
			return string(name) + " ";
		}

		string Unknown() const { return ".word $" + HexUtilities::ToHex(_op); }

		string Special(bool isMainCpu);
		string RegImm(bool isMainCpu);
		string Cop0();
		string Cop1();
		string Cop2();
		string Cache() const;

		string RspCop2() const;
		string RspMemory(const char* const (&names)[12]) const;
		static string GetElement(uint32_t element);

	public:
		int64_t Target = -1;

		N64Disassembler(uint32_t pc, uint32_t op) : _pc(pc),
																  _op(op),
																  _rs(registerNames[(op >> 21) & 0x1F]),
																  _rt(registerNames[(op >> 16) & 0x1F]),
																  _rd(registerNames[(op >> 11) & 0x1F]),
																  _imm(op & 0xFFFF),
																  _signedImm((int16_t)op)
		{
		}

		string Disassemble();
		string DisassembleRsp();
	};
}

string N64Disassembler::Special(bool isMainCpu)
{
	const bool isMove = IsRtZero();
	switch(Bits(0, 6)) {
		case 0x00: return _op == 0 ? "NOP" : Shift("SLL");
		case 0x02: return Shift("SRL");
		case 0x03: return Shift("SRA");
		case 0x04: return VariableShift("SLLV");
		case 0x06: return VariableShift("SRLV");
		case 0x07: return VariableShift("SRAV");
		case 0x08: return Join("JR", { _rs });
		case 0x09: return Bits(11, 5) == 31 ? Join("JALR", { _rs }) : Join("JALR", { _rd, _rs });
		case 0x0D: return WithCode("BREAK", Bits(6, 20));
		case 0x20: return ThreeRegisters("ADD");
		case 0x21: return isMove && !isMainCpu ? Join("MOVE", { _rd, _rs }) : ThreeRegisters("ADDU"); //(64 bits: this one only keeps 32 of them)
		case 0x22: return IsRsZero() ? Join("NEG", { _rd, _rt }) : ThreeRegisters("SUB");
		case 0x23: return IsRsZero() ? Join("NEGU", { _rd, _rt }) : ThreeRegisters("SUBU");
		case 0x24: return ThreeRegisters("AND");
		case 0x25: return isMove ? Join("MOVE", { _rd, _rs }) : ThreeRegisters("OR");
		case 0x26: return ThreeRegisters("XOR");
		case 0x27: return isMove ? Join("NOT", { _rd, _rs }) : ThreeRegisters("NOR");
		case 0x2A: return ThreeRegisters("SLT");
		case 0x2B: return ThreeRegisters("SLTU");
	}
	if(!isMainCpu) {
		return Unknown();
	}

	switch(Bits(0, 6)) {
		case 0x0C: return WithCode("SYSCALL", Bits(6, 20));
		case 0x0F: return "SYNC";
		case 0x10: return Join("MFHI", { _rd });
		case 0x11: return Join("MTHI", { _rs });
		case 0x12: return Join("MFLO", { _rd });
		case 0x13: return Join("MTLO", { _rs });
		case 0x14: return VariableShift("DSLLV");
		case 0x16: return VariableShift("DSRLV");
		case 0x17: return VariableShift("DSRAV");
		case 0x18: return Join("MULT", { _rs, _rt });
		case 0x19: return Join("MULTU", { _rs, _rt });
		case 0x1A: return Join("DIV", { _rs, _rt });
		case 0x1B: return Join("DIVU", { _rs, _rt });
		case 0x1C: return Join("DMULT", { _rs, _rt });
		case 0x1D: return Join("DMULTU", { _rs, _rt });
		case 0x1E: return Join("DDIV", { _rs, _rt });
		case 0x1F: return Join("DDIVU", { _rs, _rt });
		case 0x2C: return ThreeRegisters("DADD");
		case 0x2D: return isMove ? Join("MOVE", { _rd, _rs }) : ThreeRegisters("DADDU");
		case 0x2E: return IsRsZero() ? Join("DNEG", { _rd, _rt }) : ThreeRegisters("DSUB");
		case 0x2F: return IsRsZero() ? Join("DNEGU", { _rd, _rt }) : ThreeRegisters("DSUBU");
		case 0x30: return Join("TGE", { _rs, _rt });
		case 0x31: return Join("TGEU", { _rs, _rt });
		case 0x32: return Join("TLT", { _rs, _rt });
		case 0x33: return Join("TLTU", { _rs, _rt });
		case 0x34: return Join("TEQ", { _rs, _rt });
		case 0x36: return Join("TNE", { _rs, _rt });
		case 0x38: return Shift("DSLL");
		case 0x3A: return Shift("DSRL");
		case 0x3B: return Shift("DSRA");
		case 0x3C: return Shift("DSLL", 32);
		case 0x3E: return Shift("DSRL", 32);
		case 0x3F: return Shift("DSRA", 32);
	}
	return Unknown();
}

string N64Disassembler::RegImm(bool isMainCpu)
{
	switch(Bits(16, 5)) {
		case 0x00: return Branch("BLTZ", { _rs });
		case 0x01: return IsRsZero() ? Branch("B", {}) : Branch("BGEZ", { _rs }); //Always true with ZERO
		case 0x10: return Branch("BLTZAL", { _rs });
		case 0x11: return IsRsZero() ? Branch("BAL", {}) : Branch("BGEZAL", { _rs });
	}
	if(!isMainCpu) {
		return Unknown();
	}

	switch(Bits(16, 5)) {
		case 0x02: return Branch("BLTZL", { _rs });
		case 0x03: return Branch("BGEZL", { _rs });
		case 0x08: return Join("TGEI", { _rs, GetSignedImmediate(_signedImm) });
		case 0x09: return Join("TGEIU", { _rs, GetSignedImmediate(_signedImm) });
		case 0x0A: return Join("TLTI", { _rs, GetSignedImmediate(_signedImm) });
		case 0x0B: return Join("TLTIU", { _rs, GetSignedImmediate(_signedImm) });
		case 0x0C: return Join("TEQI", { _rs, GetSignedImmediate(_signedImm) });
		case 0x0E: return Join("TNEI", { _rs, GetSignedImmediate(_signedImm) });
		case 0x12: return Branch("BLTZALL", { _rs });
		case 0x13: return Branch("BGEZALL", { _rs });
	}
	return Unknown();
}

string N64Disassembler::Cop0()
{
	if(_op & 0x02000000) {
		switch(Bits(0, 6)) {
			case 0x01: return "TLBR";
			case 0x02: return "TLBWI";
			case 0x06: return "TLBWR";
			case 0x08: return "TLBP";
			case 0x18: return "ERET";
			default: return Unknown();
		}
	}

	const string reg = N64DisUtils::GetCop0Name(Bits(11, 5), CpuType::N64);
	switch(Bits(21, 5)) {
		case 0x00: return Join("MFC0", { _rt, reg });
		case 0x01: return Join("DMFC0", { _rt, reg });
		case 0x04: return Join("MTC0", { _rt, reg });
		case 0x05: return Join("DMTC0", { _rt, reg });
		default: return Unknown();
	}
}

string N64Disassembler::Cop1()
{
	const string ft = Fpr(Bits(16, 5));
	const string fs = Fpr(Bits(11, 5));
	const string fd = Fpr(Bits(6, 5));

	const uint32_t format = Bits(21, 5);
	switch(format) {
		case 0x00: return Join("MFC1", { _rt, fs });
		case 0x01: return Join("DMFC1", { _rt, fs });
		case 0x02: return Join("CFC1", { _rt, "FCR" + std::to_string(Bits(11, 5)) });
		case 0x04: return Join("MTC1", { _rt, fs });
		case 0x05: return Join("DMTC1", { _rt, fs });
		case 0x06: return Join("CTC1", { _rt, "FCR" + std::to_string(Bits(11, 5)) });
		case 0x08: {
			static constexpr const char* names[] = { "BC1F", "BC1T", "BC1FL", "BC1TL" };
			return Bits(18, 3) == 0 ? Branch(names[Bits(16, 2)], {}) : Unknown();
		}
		case 0x10: //One number with 32 bits, 64 bits, integers with 32 and 64 bits
		case 0x11:
		case 0x14:
		case 0x15: break;
		default: return Unknown();
	}

	static constexpr const char* formats[] = { ".S", ".D", "", "", ".W", ".L" };
	const string suffix = formats[format - 0x10];
	const uint32_t code = Bits(0, 6);
	const bool isInteger = format >= 0x14;

	switch(code) {
		case 0x20: return format == 0x10 ? Unknown() : Join("CVT.S" + suffix, { fd, fs });
		case 0x21: return format == 0x11 ? Unknown() : Join("CVT.D" + suffix, { fd, fs });
	}
	if(isInteger) {
		return Unknown();
	}

	if(code < 0x04) {
		static constexpr const char* names[] = { "ADD", "SUB", "MUL", "DIV" };
		return Join(names[code] + suffix, { fd, fs, ft });
	} else if(code < 0x10) {
		static constexpr const char* names[] = { "SQRT", "ABS", "MOV", "NEG", "ROUND.L", "TRUNC.L", "CEIL.L", "FLOOR.L", "ROUND.W", "TRUNC.W", "CEIL.W", "FLOOR.W" };
		return Join(names[code - 0x04] + suffix, { fd, fs });
	} else if(code == 0x24) {
		return Join("CVT.W" + suffix, { fd, fs });
	} else if(code == 0x25) {
		return Join("CVT.L" + suffix, { fd, fs });
	} else if(code >= 0x30) {
		static constexpr const char* names[] = { "F", "UN", "EQ", "UEQ", "OLT", "ULT", "OLE", "ULE", "SF", "NGLE", "SEQ", "NGL", "LT", "NGE", "LE", "NGT" };
		return Join(string("C.") + names[code - 0x30] + suffix, { fs, ft });
	}
	return Unknown();
}

//This coprocessor doesn't exist, but one register keeps what programs write to it
string N64Disassembler::Cop2()
{
	const string reg = "C2R" + std::to_string(Bits(11, 5));
	switch(Bits(21, 5)) {
		case 0x00: return Join("MFC2", { _rt, reg });
		case 0x01: return Join("DMFC2", { _rt, reg });
		case 0x02: return Join("CFC2", { _rt, reg });
		case 0x04: return Join("MTC2", { _rt, reg });
		case 0x05: return Join("DMTC2", { _rt, reg });
		case 0x06: return Join("CTC2", { _rt, reg });
		default: return Unknown();
	}
}

string N64Disassembler::Cache() const
{
	static constexpr const char* instructionNames[] = { "I_INDEX_INVALIDATE", "I_INDEX_LOAD_TAG", "I_INDEX_STORE_TAG", nullptr, "I_HIT_INVALIDATE", "I_FILL", "I_HIT_WRITE_BACK", nullptr };
	static constexpr const char* dataNames[] = { "D_INDEX_WRITE_BACK_INVALIDATE", "D_INDEX_LOAD_TAG", "D_INDEX_STORE_TAG", "D_CREATE_DIRTY", "D_HIT_INVALIDATE", "D_HIT_WRITE_BACK_INVALIDATE", "D_HIT_WRITE_BACK", nullptr };
	const uint32_t cache = Bits(16, 2);
	const char* name = cache == 0 ? instructionNames[Bits(18, 3)] : (cache == 1 ? dataNames[Bits(18, 3)] : nullptr);
	return Memory("CACHE", name ? name : GetImmediate(Bits(16, 5)));
}

string N64Disassembler::Disassemble()
{
	switch(Bits(26, 6)) {
		case 0x00: return Special(true);
		case 0x01: return RegImm(true);
		case 0x02: return Jump("J");
		case 0x03: return Jump("JAL");
		case 0x04:
			if(N64DisUtils::IsUnconditionalJump(_op, CpuType::N64)) {
				return Branch("B", {});
			}
			return IsRtZero() ? Branch("BEQZ", { _rs }) : Branch("BEQ", { _rs, _rt });
		case 0x05: return IsRtZero() ? Branch("BNEZ", { _rs }) : Branch("BNE", { _rs, _rt });
		case 0x06: return Branch("BLEZ", { _rs });
		case 0x07: return Branch("BGTZ", { _rs });
		case 0x08: return SignedOperation("ADDI");
		case 0x09: return IsRsZero() ? Join("LI", { _rt, GetSignedImmediate(_signedImm) }) : SignedOperation("ADDIU");
		case 0x0A: return SignedOperation("SLTI");
		case 0x0B: return SignedOperation("SLTIU");
		case 0x0C: return LogicOperation("ANDI");
		case 0x0D: return IsRsZero() ? Join("LI", { _rt, GetImmediate(_imm) }) : LogicOperation("ORI");
		case 0x0E: return LogicOperation("XORI");
		case 0x0F: return Join("LUI", { _rt, "#$" + HexUtilities::ToHex((uint16_t)_imm) });
		case 0x10: return Cop0();
		case 0x11: return Cop1();
		case 0x12: return Cop2();
		case 0x14:
			if(N64DisUtils::IsUnconditionalJump(_op, CpuType::N64)) {
				return Branch("B", {});
			}
			return IsRtZero() ? Branch("BEQZL", { _rs }) : Branch("BEQL", { _rs, _rt });
		case 0x15: return IsRtZero() ? Branch("BNEZL", { _rs }) : Branch("BNEL", { _rs, _rt });
		case 0x16: return Branch("BLEZL", { _rs });
		case 0x17: return Branch("BGTZL", { _rs });
		case 0x18: return SignedOperation("DADDI");
		case 0x19: return IsRsZero() ? Join("DLI", { _rt, GetSignedImmediate(_signedImm) }) : SignedOperation("DADDIU");
		case 0x1A: return Memory("LDL", _rt);
		case 0x1B: return Memory("LDR", _rt);
		case 0x20: return Memory("LB", _rt);
		case 0x21: return Memory("LH", _rt);
		case 0x22: return Memory("LWL", _rt);
		case 0x23: return Memory("LW", _rt);
		case 0x24: return Memory("LBU", _rt);
		case 0x25: return Memory("LHU", _rt);
		case 0x26: return Memory("LWR", _rt);
		case 0x27: return Memory("LWU", _rt);
		case 0x28: return Memory("SB", _rt);
		case 0x29: return Memory("SH", _rt);
		case 0x2A: return Memory("SWL", _rt);
		case 0x2B: return Memory("SW", _rt);
		case 0x2C: return Memory("SDL", _rt);
		case 0x2D: return Memory("SDR", _rt);
		case 0x2E: return Memory("SWR", _rt);
		case 0x2F: return Cache();
		case 0x30: return Memory("LL", _rt);
		case 0x31: return Memory("LWC1", Fpr(Bits(16, 5)));
		case 0x34: return Memory("LLD", _rt);
		case 0x35: return Memory("LDC1", Fpr(Bits(16, 5)));
		case 0x37: return Memory("LD", _rt);
		case 0x38: return Memory("SC", _rt);
		case 0x39: return Memory("SWC1", Fpr(Bits(16, 5)));
		case 0x3C: return Memory("SCD", _rt);
		case 0x3D: return Memory("SDC1", Fpr(Bits(16, 5)));
		case 0x3F: return Memory("SD", _rt);
		default: return Unknown();
	}
}

//---- RSP ----

//Which of the 8 values of the second vector are used: all, 4, 2 or 1 of them
string N64Disassembler::GetElement(uint32_t element)
{
	if(element < 2) {
		return "";
	} else if(element < 4) {
		return "[" + std::to_string(element & 1) + "Q]";
	} else if(element < 8) {
		return "[" + std::to_string(element & 3) + "H]";
	}
	return "[" + std::to_string(element & 7) + "]";
}

string N64Disassembler::RspMemory(const char* const (&names)[12]) const
{
	static constexpr uint8_t scales[] = { 1, 2, 4, 8, 16, 16, 8, 8, 16, 16, 16, 16 };
	const uint32_t type = Bits(11, 5);
	if(type >= std::size(names) || !names[type]) {
		return Unknown();
	}
	const int32_t offset = ((int32_t)(_op << 25) >> 25) * scales[type];
	return Memory(names[type], Vector(Bits(16, 5)) + "[" + std::to_string(Bits(7, 4)) + "]", offset);
}

string N64Disassembler::RspCop2() const
{
	if(!(_op & 0x02000000)) {
		static constexpr const char* controlNames[] = { "VCO", "VCC", "VCE", "VCE" };
		const string vector = Vector(Bits(11, 5)) + "[" + std::to_string(Bits(7, 4)) + "]";
		switch(Bits(21, 5)) {
			case 0x00: return Join("MFC2", { _rt, vector });
			case 0x02: return Join("CFC2", { _rt, controlNames[Bits(11, 2)] });
			case 0x04: return Join("MTC2", { _rt, vector });
			case 0x06: return Join("CTC2", { _rt, controlNames[Bits(11, 2)] });
			default: return Unknown();
		}
	}

	static constexpr const char* names[] = {
		"VMULF",
		"VMULU",
		"VRNDP",
		"VMULQ",
		"VMUDL",
		"VMUDM",
		"VMUDN",
		"VMUDH",
		"VMACF",
		"VMACU",
		"VRNDN",
		"VMACQ",
		"VMADL",
		"VMADM",
		"VMADN",
		"VMADH",
		"VADD",
		"VSUB",
		"VSUT",
		"VABS",
		"VADDC",
		"VSUBC",
		"VADDB",
		"VSUBB",
		"VACCB",
		"VSUCB",
		"VSAD",
		"VSAC",
		"VSUM",
		"VSAR",
		"VACC",
		"VSUC",
		"VLT",
		"VEQ",
		"VNE",
		"VGE",
		"VCL",
		"VCH",
		"VCR",
		"VMRG",
		"VAND",
		"VNAND",
		"VOR",
		"VNOR",
		"VXOR",
		"VNXOR",
		"V056",
		"V057",
		"VRCP",
		"VRCPL",
		"VRCPH",
		"VMOV",
		"VRSQ",
		"VRSQL",
		"VRSQH",
		"VNOP",
		"VEXTT",
		"VEXTQ",
		"VEXTN",
		"V073",
		"VINST",
		"VINSQ",
		"VINSN",
		"VNULL"
	};
	const uint32_t code = Bits(0, 6);
	const string vt = Vector(Bits(16, 5)) + GetElement(Bits(21, 4));
	const string vs = Vector(Bits(11, 5));
	const string vd = Vector(Bits(6, 5));
	if(code == 0x37 || code == 0x3F) {
		return names[code];
	} else if(code == 0x0B) {
		return Join(names[code], { vd }); //This one only uses the accumulator
	} else if(code == 0x1D && Bits(21, 4) >= 8 && Bits(21, 4) <= 10) {
		static constexpr const char* accumulatorNames[] = { "ACC_HI", "ACC_MD", "ACC_LO" };
		return Join("VSAR", { vd, accumulatorNames[Bits(21, 4) - 8] });
	} else if(code >= 0x30 && code < 0x37) {
		//These only calculate one value
		return Join(names[code], { vd + "[" + std::to_string(Bits(11, 3)) + "]", vt });
	}
	return Join(names[code], { vd, vs, vt });
}

string N64Disassembler::DisassembleRsp()
{
	static constexpr const char* loadNames[12] = { "LBV", "LSV", "LLV", "LDV", "LQV", "LRV", "LPV", "LUV", "LHV", "LFV", nullptr, "LTV" };
	static constexpr const char* storeNames[12] = { "SBV", "SSV", "SLV", "SDV", "SQV", "SRV", "SPV", "SUV", "SHV", "SFV", "SWV", "STV" };

	string text;
	switch(Bits(26, 6)) {
		case 0x00: text = Special(false); break;
		case 0x01: text = RegImm(false); break;

		case 0x02:
		case 0x03:
		case 0x04:
		case 0x05:
		case 0x06:
		case 0x07:
		case 0x08:
		case 0x09:
		case 0x0A:
		case 0x0B:
		case 0x0C:
		case 0x0D:
		case 0x0E:
		case 0x0F:
		case 0x20:
		case 0x21:
		case 0x23:
		case 0x24:
		case 0x25:
		case 0x27:
		case 0x28:
		case 0x29:
		case 0x2B: text = Disassemble(); break;

		case 0x10:
			switch(Bits(21, 5)) {
				case 0x00: return Join("MFC0", { _rt, N64DisUtils::GetCop0Name(Bits(11, 5), CpuType::N64Rsp) });
				case 0x04: return Join("MTC0", { _rt, N64DisUtils::GetCop0Name(Bits(11, 5), CpuType::N64Rsp) });
				default: return Unknown();
			}

		case 0x12: return RspCop2();
		case 0x32: return RspMemory(loadNames);
		case 0x3A: return RspMemory(storeNames);
		default: return Unknown();
	}

	if(Target >= 0) {
		//The program can't leave the 4 KB of its memory
		Target = 0x1000 | (Target & 0xFFC);
	}
	return text;
}

static string GetText(uint32_t pc, uint32_t op, CpuType cpuType, int64_t& target)
{
	N64Disassembler disassembler(pc, op);
	string text = cpuType == CpuType::N64Rsp ? disassembler.DisassembleRsp() : disassembler.Disassemble();
	target = disassembler.Target;
	return text;
}

static string GetTarget(int64_t target, CpuType cpuType)
{
	return "$" + (cpuType == CpuType::N64Rsp ? HexUtilities::ToHex((uint16_t)target) : HexUtilities::ToHex((uint32_t)target));
}

string N64DisUtils::Disassemble(uint32_t pc, uint32_t op, CpuType cpuType)
{
	int64_t target;
	string text = GetText(pc, op, cpuType, target);
	return target >= 0 ? text + GetTarget(target, cpuType) : text;
}

bool N64DisUtils::IsValid(uint32_t op, CpuType cpuType)
{
	return Disassemble(0, op, cpuType)[0] != '.';
}

void N64DisUtils::GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, LabelManager* labelManager, EmuSettings* settings)
{
	const uint8_t* byteCode = info.GetByteCode();
	const CpuType cpuType = info.GetCpuType();
	const uint32_t op = ((uint32_t)byteCode[0] << 24) | (byteCode[1] << 16) | (byteCode[2] << 8) | byteCode[3];
	int64_t target;
	string text = GetText(DebugUtilities::GetDisplayAddress(cpuType, memoryAddr), op, cpuType, target);
	if(settings->GetDebugConfig().UseLowerCaseDisassembly) {
		std::transform(text.begin(), text.end(), text.begin(), ::tolower);
	}
	out += text;

	if(target >= 0) {
		const MemoryType memType = DebugUtilities::GetCpuMemoryType(cpuType);
		const uint32_t position = DebugUtilities::GetMemoryAddress(memType, (uint32_t)target);
		const uint32_t size = IsMainCpu(cpuType) ? DebugUtilities::N64MemorySize : DebugUtilities::N64RspMemorySize;
		AddressInfo address = { (int32_t)position, memType };
		string label = labelManager && position < size ? labelManager->GetLabel(address) : "";
		out += label.empty() ? GetTarget(target, cpuType) : label;
	}
}

EffectiveAddressInfo N64DisUtils::GetEffectiveAddress(uint32_t op, const BaseState& cpuState, CpuType cpuType, N64Console* console)
{
	const uint32_t type = op >> 26;
	const uint32_t rs = (op >> 21) & 0x1F;
	uint8_t size = 0;
	switch(type) {
		case 0x20:
		case 0x24:
		case 0x28: size = 1; break;

		case 0x21:
		case 0x25:
		case 0x29: size = 2; break;

		case 0x23:
		case 0x27:
		case 0x2B: size = 4; break;
	}

	if(!IsMainCpu(cpuType)) {
		const uint32_t base = ((const N64RspState&)cpuState).R[rs];
		uint32_t address;
		if(type == 0x32 || type == 0x3A) {
			//A part of a vector: the address only
			static constexpr uint8_t scales[] = { 1, 2, 4, 8, 16, 16, 8, 8, 16, 16, 16, 16 };
			const uint32_t code = (op >> 11) & 0x1F;
			if(code >= std::size(scales) || !IsValid(op, cpuType)) {
				return {};
			}
			address = base + ((int32_t)(op << 25) >> 25) * scales[code];
			size = code < 3 ? scales[code] : (code == 3 ? 8 : 0);
		} else if(size > 0) {
			address = base + (uint32_t)(int32_t)(int16_t)op;
		} else {
			return {};
		}
		address &= 0xFFF;
		return { address, address + size <= 0x1000 ? size : (uint8_t)0 };
	}

	uint64_t alignment = 1;
	switch(type) {
		case 0x22:
		case 0x26:
		case 0x2A:
		case 0x2E: //LWL, LWR, SWL, SWR: a part of this value
			alignment = 4;
			[[fallthrough]];
		case 0x30:
		case 0x31:
		case 0x38:
		case 0x39: size = 4; break;

		case 0x1A:
		case 0x1B:
		case 0x2C:
		case 0x2D: //LDL, LDR, SDL, SDR
			alignment = 8;
			[[fallthrough]];
		case 0x34:
		case 0x35:
		case 0x37:
		case 0x3C:
		case 0x3D:
		case 0x3F: size = 8; break;
	}
	if(size == 0) {
		return {};
	}

	const uint64_t address = ((const N64CpuState&)cpuState).R[rs] + (uint64_t)(int64_t)(int16_t)op;
	const uint32_t position = console->GetPosition(address & ~(alignment - 1));
	if(position >= DebugUtilities::N64MemorySize) {
		return {};
	}
	//The debugger can't read the console's registers
	const bool isMemory = N64Console::GetAbsoluteAddress(position, cpuType).Address >= 0;
	return { position, isMemory ? size : (uint8_t)0 };
}
