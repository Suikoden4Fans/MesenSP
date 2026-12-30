#include "pch.h"
#include "Dreamcast/Debugger/Sh4DisUtils.h"
#include "Dreamcast/DreamcastTypes.h"
#include "MD/Debugger/Sh2DisUtils.h"
#include "MD/MdTypes.h"
#include "MD/Sh2/Sh2Core.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/DisassemblyInfo.h"
#include "Shared/EmuSettings.h"

struct Sh4Pattern
{
	uint16_t Mask;
	uint16_t Value;
	const char* Format;
};

//The instructions that the SH-2 doesn't have. Format codes (after %):
//n, m: Rn, Rm - b: register of the other bank - f, g: FRn, FRm - N, M: the same ones, or DRn, DRm with double precision - x, y: the same
//ones, or pairs (DRn, XDn) when pairs are transferred - s: size of the transfers - d: DRn - V, W: vectors FVn, FVm
static constexpr Sh4Pattern sh4Patterns[] = {
	{ 0xFFFF, 0x0038, "LDTLB" },
	{ 0xFFFF, 0x0048, "CLRS" },
	{ 0xFFFF, 0x0058, "SETS" },
	{ 0xF0FF, 0x0032, "STC SSR,%n" },
	{ 0xF0FF, 0x0042, "STC SPC,%n" },
	{ 0xF08F, 0x0082, "STC %b,%n" },
	{ 0xF0FF, 0x003A, "STC SGR,%n" },
	{ 0xF0FF, 0x00FA, "STC DBR,%n" },
	{ 0xF0FF, 0x005A, "STS FPUL,%n" },
	{ 0xF0FF, 0x006A, "STS FPSCR,%n" },
	{ 0xF0FF, 0x0083, "PREF @%n" },
	{ 0xF0FF, 0x0093, "OCBI @%n" },
	{ 0xF0FF, 0x00A3, "OCBP @%n" },
	{ 0xF0FF, 0x00B3, "OCBWB @%n" },
	{ 0xF0FF, 0x00C3, "MOVCA.L R0,@%n" },

	{ 0xF0FF, 0x4032, "STC.L SGR,@-%n" },
	{ 0xF0FF, 0x4033, "STC.L SSR,@-%n" },
	{ 0xF0FF, 0x4043, "STC.L SPC,@-%n" },
	{ 0xF08F, 0x4083, "STC.L %b,@-%n" },
	{ 0xF0FF, 0x40F2, "STC.L DBR,@-%n" },
	{ 0xF0FF, 0x4052, "STS.L FPUL,@-%n" },
	{ 0xF0FF, 0x4062, "STS.L FPSCR,@-%n" },
	{ 0xF0FF, 0x4037, "LDC.L @%n+,SSR" },
	{ 0xF0FF, 0x4036, "LDC.L @%n+,SGR" },
	{ 0xF0FF, 0x4047, "LDC.L @%n+,SPC" },
	{ 0xF08F, 0x4087, "LDC.L @%n+,%b" },
	{ 0xF0FF, 0x40F6, "LDC.L @%n+,DBR" },
	{ 0xF0FF, 0x4056, "LDS.L @%n+,FPUL" },
	{ 0xF0FF, 0x4066, "LDS.L @%n+,FPSCR" },
	{ 0xF0FF, 0x403E, "LDC %n,SSR" },
	{ 0xF0FF, 0x403A, "LDC %n,SGR" },
	{ 0xF0FF, 0x404E, "LDC %n,SPC" },
	{ 0xF08F, 0x408E, "LDC %n,%b" },
	{ 0xF0FF, 0x40FA, "LDC %n,DBR" },
	{ 0xF0FF, 0x405A, "LDS %n,FPUL" },
	{ 0xF0FF, 0x406A, "LDS %n,FPSCR" },
	{ 0xF00F, 0x400C, "SHAD %m,%n" },
	{ 0xF00F, 0x400D, "SHLD %m,%n" },

	{ 0xF00F, 0xF000, "FADD %M,%N" },
	{ 0xF00F, 0xF001, "FSUB %M,%N" },
	{ 0xF00F, 0xF002, "FMUL %M,%N" },
	{ 0xF00F, 0xF003, "FDIV %M,%N" },
	{ 0xF00F, 0xF004, "FCMP/EQ %M,%N" },
	{ 0xF00F, 0xF005, "FCMP/GT %M,%N" },
	{ 0xF00F, 0xF006, "FMOV%s @(R0,%m),%x" },
	{ 0xF00F, 0xF007, "FMOV%s %y,@(R0,%n)" },
	{ 0xF00F, 0xF008, "FMOV%s @%m,%x" },
	{ 0xF00F, 0xF009, "FMOV%s @%m+,%x" },
	{ 0xF00F, 0xF00A, "FMOV%s %y,@%n" },
	{ 0xF00F, 0xF00B, "FMOV%s %y,@-%n" },
	{ 0xF00F, 0xF00C, "FMOV %y,%x" },
	{ 0xF00F, 0xF00E, "FMAC FR0,%g,%f" },
	{ 0xF0FF, 0xF00D, "FSTS FPUL,%f" },
	{ 0xF0FF, 0xF01D, "FLDS %f,FPUL" },
	{ 0xF0FF, 0xF02D, "FLOAT FPUL,%N" },
	{ 0xF0FF, 0xF03D, "FTRC %N,FPUL" },
	{ 0xF0FF, 0xF04D, "FNEG %N" },
	{ 0xF0FF, 0xF05D, "FABS %N" },
	{ 0xF0FF, 0xF06D, "FSQRT %N" },
	{ 0xF0FF, 0xF07D, "FSRRA %f" },
	{ 0xF0FF, 0xF08D, "FLDI0 %f" },
	{ 0xF0FF, 0xF09D, "FLDI1 %f" },
	{ 0xF1FF, 0xF0AD, "FCNVSD FPUL,%d" },
	{ 0xF1FF, 0xF0BD, "FCNVDS %d,FPUL" },
	{ 0xF0FF, 0xF0ED, "FIPR %W,%V" },
	{ 0xF1FF, 0xF0FD, "FSCA FPUL,%d" },
	{ 0xF3FF, 0xF1FD, "FTRV XMTRX,%V" },
	{ 0xFFFF, 0xF3FD, "FSCHG" },
	{ 0xFFFF, 0xFBFD, "FRCHG" },
};

string Sh4DisUtils::Disassemble(uint32_t pc, uint16_t op, uint8_t flags)
{
	for(const Sh4Pattern& pattern : sh4Patterns) {
		if((op & pattern.Mask) != pattern.Value) {
			continue;
		}

		int n = (op >> 8) & 0x0F;
		int m = (op >> 4) & 0x0F;
		bool isDouble = (flags & DoublePrecision) != 0;
		bool isPair = (flags & PairTransfer) != 0;
		auto getPair = [](int reg) { return (reg & 1 ? "XD" : "DR") + std::to_string(reg & 0x0E); };

		string out;
		for(const char* c = pattern.Format; *c; c++) {
			if(*c != '%') {
				out += *c;
				continue;
			}

			c++;
			switch(*c) {
				case 'n': out += "R" + std::to_string(n); break;
				case 'm': out += "R" + std::to_string(m); break;
				case 'b': out += "R" + std::to_string(m & 7) + "_BANK"; break;
				case 'f': out += "FR" + std::to_string(n); break;
				case 'g': out += "FR" + std::to_string(m); break;
				case 'N': out += (isDouble ? "DR" : "FR") + std::to_string(isDouble ? n & 0x0E : n); break;
				case 'M': out += (isDouble ? "DR" : "FR") + std::to_string(isDouble ? m & 0x0E : m); break;
				case 'x': out += isPair ? getPair(n) : "FR" + std::to_string(n); break;
				case 'y': out += isPair ? getPair(m) : "FR" + std::to_string(m); break;
				case 's': out += isPair ? ".D" : ".S"; break;
				case 'd': out += "DR" + std::to_string(n & 0x0E); break;
				case 'V': out += "FV" + std::to_string(n & 0x0C); break;
				case 'W': out += "FV" + std::to_string((n & 0x03) * 4); break;
			}
		}
		return out;
	}
	return Sh2Core::Disassemble(pc, op);
}

bool Sh4DisUtils::IsValid(uint16_t op)
{
	static const vector<bool> validInstructions = []() {
		vector<bool> valid;
		for(uint32_t i = 0; i < 0x10000; i++) {
			valid.push_back(Disassemble(0, (uint16_t)i, 0)[0] != '.');
		}
		return valid;
	}();
	return validInstructions[op];
}

void Sh4DisUtils::GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, EmuSettings* settings)
{
	uint8_t* byteCode = info.GetByteCode();
	string text = Disassemble(DebugUtilities::GetDisplayAddress(CpuType::DreamcastSh4, memoryAddr), byteCode[0] | (byteCode[1] << 8), info.GetFlags());
	if(settings->GetDebugConfig().UseLowerCaseDisassembly) {
		std::transform(text.begin(), text.end(), text.begin(), ::tolower);
	}
	out += text;
}

EffectiveAddressInfo Sh4DisUtils::GetEffectiveAddress(uint16_t op, uint8_t flags, const DreamcastSh4State& state)
{
	uint32_t r0 = state.R[0];
	uint32_t rn = state.R[(op >> 8) & 0x0F];
	uint32_t rm = state.R[(op >> 4) & 0x0F];

	switch(op >> 12) {
		case 0x0:
			switch(op & 0xFF) {
				case 0x83: //PREF
				case 0x93: //OCBI
				case 0xA3: //OCBP
				case 0xB3: //OCBWB
				case 0xC3: //MOVCA.L
					return { rn, 4 };
			}
			break;

		case 0x4:
			if((op & 0x0F) == 0x03 || (op & 0xFF) == 0x32 || (op & 0xFF) == 0x52 || (op & 0xFF) == 0x62 || (op & 0xFF) == 0xF2) {
				return { rn - 4, 4 }; //STC.L, STS.L
			} else if((op & 0x0F) == 0x07 || (op & 0xFF) == 0x36 || (op & 0xFF) == 0x56 || (op & 0xFF) == 0x66 || (op & 0xFF) == 0xF6) {
				return { rn, 4 }; //LDC.L, LDS.L
			}
			break;

		case 0xF: {
			//Pairs: only the first value is shown
			uint32_t size = flags & PairTransfer ? 8 : 4;
			switch(op & 0x0F) {
				case 0x06: return { r0 + rm, 4 };
				case 0x07: return { r0 + rn, 4 };
				case 0x08:
				case 0x09: return { rm, 4 };
				case 0x0A: return { rn, 4 };
				case 0x0B: return { rn - size, 4 };
			}
			return {};
		}
	}

	M32xSh2State sh2State = {};
	memcpy(sh2State.R, state.R, sizeof(state.R));
	sh2State.PC = state.PC;
	sh2State.GBR = state.GBR;
	return Sh2DisUtils::GetEffectiveAddress(op, sh2State);
}
