#include "pch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/Debugger.h"
#include "Dreamcast/Debugger/DreamcastDebugger.h"
#include "Dreamcast/DreamcastConsole.h"
#include "Dreamcast/DreamcastTypes.h"

unordered_map<string, int64_t>& ExpressionEvaluator::GetDreamcastTokens()
{
	//Main processor: the names of the SH-2, and those that only the SH-4 has. The floating point registers are the bits of the values.
	static unordered_map<string, int64_t> sh4Tokens = [this]() {
		unordered_map<string, int64_t> tokens = GetSh2Tokens();
		tokens["ssr"] = EvalValues::RegSSR;
		tokens["spc"] = EvalValues::RegSPC;
		tokens["sgr"] = EvalValues::RegSGR;
		tokens["dbr"] = EvalValues::RegDBR;
		tokens["fpul"] = EvalValues::RegFPUL;
		tokens["fpscr"] = EvalValues::RegFPSCR;
		for(int i = 0; i < 16; i++) {
			tokens["fr" + std::to_string(i)] = EvalValues::FR0 + i;
		}
		return tokens;
	}();
	return _cpuType == CpuType::DreamcastSh4 ? sh4Tokens : GetNdsTokens();
}

//Games made with Windows CE have virtual addresses in their registers
uint32_t ExpressionEvaluator::GetDreamcastRealAddress(uint32_t address)
{
	int64_t realAddress = ((DreamcastConsole*)_debugger->GetConsole())->GetRealAddress(address);
	return realAddress >= 0 ? (uint32_t)realAddress : address;
}

int64_t ExpressionEvaluator::GetDreamcastTokenValue(int64_t token, EvalResultType& resultType)
{
	DreamcastDebugger* debugger = (DreamcastDebugger*)_cpuDebugger;
	auto ppu = [=]() -> DreamcastPpuState {
		DreamcastPpuState state;
		debugger->GetPpuState(state);
		return state;
	};

	switch(token) {
		case EvalValues::PpuFrameCount: return ppu().FrameCount;
		case EvalValues::PpuCycle: return ppu().Cycle;
		case EvalValues::PpuScanline: return ppu().Scanline;
	}

	if(_cpuType == CpuType::DreamcastArm7) {
		DreamcastArm7State& s = (DreamcastArm7State&)debugger->GetState();
		if(token == EvalValues::R15) {
			return debugger->GetProgramCounter(true);
		} else if(token >= EvalValues::R0 && token <= EvalValues::R14) {
			return s.R[token - EvalValues::R0];
		}
		return token == EvalValues::CPSR ? s.CPSR : 0;
	}

	DreamcastSh4State& s = (DreamcastSh4State&)debugger->GetState();
	if(token >= EvalValues::R0 && token <= EvalValues::R15) {
		return s.R[token - EvalValues::R0];
	} else if(token >= EvalValues::FR0 && token <= EvalValues::FR15) {
		return s.FR[token - EvalValues::FR0];
	}

	switch(token) {
		case EvalValues::RegSP: return s.R[15];
		case EvalValues::RegSR: return s.SR;
		case EvalValues::RegPC: return s.PC;
		case EvalValues::RegPR: return s.PR;
		case EvalValues::RegGBR: return s.GBR;
		case EvalValues::RegVBR: return s.VBR;
		case EvalValues::RegMACH: return s.MACH;
		case EvalValues::RegMACL: return s.MACL;
		case EvalValues::RegSSR: return s.SSR;
		case EvalValues::RegSPC: return s.SPC;
		case EvalValues::RegSGR: return s.SGR;
		case EvalValues::RegDBR: return s.DBR;
		case EvalValues::RegFPUL: return s.FPUL;
		case EvalValues::RegFPSCR: return s.FPSCR;
		default: return 0;
	}
}
