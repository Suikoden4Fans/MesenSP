#include "pch.h"
#include "Arcade/ArcadeTypes.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/IDebugger.h"

//The same processors as the Mega Drive
int64_t ExpressionEvaluator::GetArcadeTokenValue(int64_t token, EvalResultType& resultType)
{
	if(token == EvalValues::PpuFrameCount || token == EvalValues::PpuCycle || token == EvalValues::PpuScanline) {
		ArcadeVideoState video;
		_cpuDebugger->GetPpuState(video);
		switch(token) {
			case EvalValues::PpuFrameCount: return video.FrameCount;
			case EvalValues::PpuCycle: return video.Cycle;
			default: return video.Scanline;
		}
	}
	return _cpuType == CpuType::ArcadeM68k ? GetMdM68kTokenValue(token, resultType) : GetMdZ80TokenValue(token, resultType);
}
