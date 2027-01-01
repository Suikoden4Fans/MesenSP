#include "pch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugUtilities.h"
#include "N64/Debugger/N64Debugger.h"
#include "N64/Debugger/N64DisUtils.h"
#include "N64/N64Types.h"

static void AddToken(unordered_map<string, int64_t>& tokens, string name, int64_t value)
{
	std::transform(name.begin(), name.end(), name.begin(), ::tolower);
	tokens.emplace(name, value);
}

static void AddSharedTokens(unordered_map<string, int64_t>& tokens)
{
	tokens.emplace("pc", EvalValues::RegPC);
	tokens.emplace("frame", EvalValues::PpuFrameCount);
	tokens.emplace("cycle", EvalValues::PpuCycle);
	tokens.emplace("scanline", EvalValues::PpuScanline);
	for(int i = 0; i < 32; i++) {
		AddToken(tokens, N64DisUtils::GetRegisterName(i), EvalValues::Mips0 + i);
		AddToken(tokens, "r" + std::to_string(i), EvalValues::Mips0 + i);
	}
	tokens.emplace("s8", EvalValues::Mips0 + 30); //Other name of FP
}

unordered_map<string, int64_t>& ExpressionEvaluator::GetN64Tokens()
{
	static unordered_map<string, int64_t> supportedTokens = []() {
		unordered_map<string, int64_t> tokens = {
			{ "hi", EvalValues::RegHI },
			{ "lo", EvalValues::RegLO },
			{ "sr", EvalValues::RegSR },
			{ "cause", EvalValues::RegCAUSE },
			{ "epc", EvalValues::RegEPC },
			{ "badvaddr", EvalValues::RegBADVADDR },
			{ "count", EvalValues::RegCOUNT },
			{ "compare", EvalValues::RegCOMPARE },
			{ "entryhi", EvalValues::RegENTRYHI }
		};
		AddSharedTokens(tokens);
		for(int i = 0; i < 32; i++) {
			AddToken(tokens, "f" + std::to_string(i), EvalValues::Fpr0 + i);
		}
		return tokens;
	}();
	return supportedTokens;
}

unordered_map<string, int64_t>& ExpressionEvaluator::GetN64RspTokens()
{
	static unordered_map<string, int64_t> supportedTokens = []() {
		unordered_map<string, int64_t> tokens = {
			{ "vco", EvalValues::RegVCO },
			{ "vcc", EvalValues::RegVCC },
			{ "vce", EvalValues::RegVCE },
			{ "halted", EvalValues::RspHalted }
		};
		AddSharedTokens(tokens);
		return tokens;
	}();
	return supportedTokens;
}

int64_t ExpressionEvaluator::GetN64TokenValue(int64_t token, EvalResultType& resultType)
{
	N64Debugger* debugger = (N64Debugger*)_cpuDebugger;
	if(token >= EvalValues::PpuFrameCount && token <= EvalValues::PpuScanline) {
		N64PpuState ppu;
		debugger->GetPpuState(ppu);
		switch(token) {
			case EvalValues::PpuFrameCount: return ppu.FrameCount;
			case EvalValues::PpuCycle: return ppu.Cycle;
			case EvalValues::PpuScanline: return ppu.Scanline;
			default: return 0;
		}
	}

	if(token >= EvalValues::Mips0 && token <= EvalValues::Mips31) {
		//Conditions are often checked for each instruction, and most of them only need these registers
		return debugger->GetRegister((int)(token - EvalValues::Mips0));
	}

	if(_cpuType == CpuType::N64Rsp) {
		N64RspState& s = (N64RspState&)debugger->GetState();
		switch(token) {
			case EvalValues::RegPC: return s.PC;
			case EvalValues::RegVCO: return s.VCO;
			case EvalValues::RegVCC: return s.VCC;
			case EvalValues::RegVCE: return s.VCE;
			case EvalValues::RspHalted: return ReturnBool(s.Halted, resultType);
			default: return 0;
		}
	}

	//The 32 lower bits, like for the registers: the addresses have 32 bits
	N64CpuState& s = (N64CpuState&)debugger->GetState();
	if(token >= EvalValues::Fpr0 && token <= EvalValues::Fpr31) {
		return (uint32_t)s.F[token - EvalValues::Fpr0];
	}
	switch(token) {
		case EvalValues::RegPC: return (uint32_t)s.PC;
		case EvalValues::RegHI: return (uint32_t)s.HI;
		case EvalValues::RegLO: return (uint32_t)s.LO;
		case EvalValues::RegBADVADDR: return (uint32_t)s.Cop0[8];
		case EvalValues::RegCOUNT: return (uint32_t)s.Cop0[9];
		case EvalValues::RegENTRYHI: return (uint32_t)s.Cop0[10];
		case EvalValues::RegCOMPARE: return (uint32_t)s.Cop0[11];
		case EvalValues::RegSR: return (uint32_t)s.Cop0[12];
		case EvalValues::RegCAUSE: return (uint32_t)s.Cop0[13];
		case EvalValues::RegEPC: return (uint32_t)s.Cop0[14];
		default: return 0;
	}
}
