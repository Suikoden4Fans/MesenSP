#include "pch.h"
#include "PSX/Debugger/PsxTraceLogger.h"
#include "PSX/Debugger/PsxDisUtils.h"
#include "PSX/PsxConsole.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugTypes.h"

PsxTraceLogger::PsxTraceLogger(Debugger* debugger, IDebugger* cpuDebugger, PsxConsole* console) : BaseTraceLogger(debugger, cpuDebugger, CpuType::Psx)
{
	_psxConsole = console;
}

RowDataType PsxTraceLogger::GetFormatTagType(string& tag)
{
	for(int i = 0; i < 32; i++) {
		if(tag == PsxDisUtils::GetRegisterName(i) || tag == "R" + std::to_string(i)) {
			return (RowDataType)((int)RowDataType::Mips0 + i);
		}
	}

	if(tag == "HI") {
		return RowDataType::HI;
	} else if(tag == "LO") {
		return RowDataType::LO;
	} else if(tag == "SR") {
		return RowDataType::SR;
	} else if(tag == "CAUSE") {
		return RowDataType::CAUSE;
	} else if(tag == "EPC") {
		return RowDataType::EPC;
	}
	return RowDataType::Text;
}

void PsxTraceLogger::GetTraceRow(string& output, PsxCpuState& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo)
{
	for(RowPart& rowPart : _rowParts) {
		if(rowPart.DataType >= RowDataType::Mips0 && rowPart.DataType <= RowDataType::Mips31) {
			WriteIntValue(output, cpuState.R[(int)rowPart.DataType - (int)RowDataType::Mips0], rowPart);
			continue;
		}

		switch(rowPart.DataType) {
			case RowDataType::HI: WriteIntValue(output, cpuState.HI, rowPart); break;
			case RowDataType::LO: WriteIntValue(output, cpuState.LO, rowPart); break;
			case RowDataType::SR: WriteIntValue(output, cpuState.SR, rowPart); break;
			case RowDataType::CAUSE: WriteIntValue(output, cpuState.CAUSE, rowPart); break;
			case RowDataType::EPC: WriteIntValue(output, cpuState.EPC, rowPart); break;
			default: ProcessSharedTag(rowPart, output, cpuState, ppuState, disassemblyInfo); break;
		}
	}
}

void PsxTraceLogger::LogPpuState()
{
	PsxPpuState ppu = _psxConsole->GetPpuState();
	_ppuState[_currentPos] = { ppu.Cycle, ppu.Cycle, (int32_t)ppu.Scanline, ppu.FrameCount };
}
