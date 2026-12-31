#include "pch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugUtilities.h"
#include "PSX/Debugger/PsxDebugger.h"
#include "PSX/Debugger/PsxDisUtils.h"
#include "PSX/PsxTypes.h"

unordered_map<string, int64_t>& ExpressionEvaluator::GetPsxTokens()
{
	static unordered_map<string, int64_t> supportedTokens = []() {
		unordered_map<string, int64_t> tokens = {
			{ "hi", EvalValues::RegHI },
			{ "lo", EvalValues::RegLO },
			{ "pc", EvalValues::RegPC },
			{ "sr", EvalValues::RegSR },
			{ "cause", EvalValues::RegCAUSE },
			{ "epc", EvalValues::RegEPC },
			{ "frame", EvalValues::PpuFrameCount },
			{ "cycle", EvalValues::PpuCycle },
			{ "scanline", EvalValues::PpuScanline }
		};
		auto add = [&](string name, int64_t value) {
			std::transform(name.begin(), name.end(), name.begin(), ::tolower);
			tokens.emplace(name, value);
		};
		for(int i = 0; i < 32; i++) {
			add(PsxDisUtils::GetRegisterName(i), EvalValues::Mips0 + i);
			add("r" + std::to_string(i), EvalValues::Mips0 + i);
			add(PsxDisUtils::GetGteName(i, false), EvalValues::GteData0 + i);
			add(PsxDisUtils::GetGteName(i, true), EvalValues::GteControl0 + i);
		}
		add("s8", EvalValues::Mips0 + 30); //Other name of FP
		return tokens;
	}();
	return supportedTokens;
}

int64_t ExpressionEvaluator::GetPsxTokenValue(int64_t token, EvalResultType& resultType)
{
	PsxDebugger* debugger = (PsxDebugger*)_cpuDebugger;
	if(token >= EvalValues::PpuFrameCount && token <= EvalValues::PpuScanline) {
		PsxPpuState ppu;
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

	PsxCpuState& s = (PsxCpuState&)debugger->GetState();
	if(token >= EvalValues::GteData0 && token <= EvalValues::GteData31) {
		return s.GteData[token - EvalValues::GteData0];
	} else if(token >= EvalValues::GteControl0 && token <= EvalValues::GteControl31) {
		return s.GteControl[token - EvalValues::GteControl0];
	}

	switch(token) {
		case EvalValues::RegHI: return s.HI;
		case EvalValues::RegLO: return s.LO;
		case EvalValues::RegPC: return s.PC;
		case EvalValues::RegSR: return s.SR;
		case EvalValues::RegCAUSE: return s.CAUSE;
		case EvalValues::RegEPC: return s.EPC;
		default: return 0;
	}
}
