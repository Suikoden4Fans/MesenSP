#include "pch.h"
#include "N64/Debugger/N64TraceLogger.h"
#include "N64/Debugger/N64DisUtils.h"
#include "N64/N64Console.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugTypes.h"

static TraceLogPpuState GetPpuState(N64Console* console)
{
	N64PpuState ppu = console->GetPpuState();
	return { ppu.Cycle, ppu.Cycle, (int32_t)ppu.Scanline, ppu.FrameCount };
}

//The 32 registers of both processors, by name or by number
static bool GetRegisterTag(const string& tag, RowDataType& type)
{
	for(int i = 0; i < 32; i++) {
		if(tag == N64DisUtils::GetRegisterName(i) || tag == "R" + std::to_string(i)) {
			type = (RowDataType)((int)RowDataType::Mips0 + i);
			return true;
		}
	}
	return false;
}

//---- Main processor ----

N64TraceLogger::N64TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, N64Console* console) : BaseTraceLogger(debugger, cpuDebugger, CpuType::N64)
{
	_n64Console = console;
}

RowDataType N64TraceLogger::GetFormatTagType(string& tag)
{
	RowDataType type;
	if(GetRegisterTag(tag, type)) {
		return type;
	}
	for(int i = 0; i < 32; i++) {
		if(tag == "F" + std::to_string(i)) {
			return (RowDataType)((int)RowDataType::Fpr0 + i);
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

void N64TraceLogger::GetTraceRow(string& output, N64CpuState& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo)
{
	//Nearly all games only use the 32 lower bits of the registers. [A0,16h] shows all of them.
	auto write = [&](uint64_t value, RowPart& rowPart) {
		if(rowPart.MinWidth > 8) {
			WriteIntValue(output, value, rowPart);
		} else {
			WriteIntValue(output, (uint32_t)value, rowPart);
		}
	};

	for(RowPart& rowPart : _rowParts) {
		if(rowPart.DataType >= RowDataType::Mips0 && rowPart.DataType <= RowDataType::Mips31) {
			write(cpuState.R[(int)rowPart.DataType - (int)RowDataType::Mips0], rowPart);
			continue;
		} else if(rowPart.DataType >= RowDataType::Fpr0 && rowPart.DataType <= RowDataType::Fpr31) {
			write(cpuState.F[(int)rowPart.DataType - (int)RowDataType::Fpr0], rowPart);
			continue;
		}

		switch(rowPart.DataType) {
			case RowDataType::HI: write(cpuState.HI, rowPart); break;
			case RowDataType::LO: write(cpuState.LO, rowPart); break;
			case RowDataType::SR: write(cpuState.Cop0[12], rowPart); break;
			case RowDataType::CAUSE: write(cpuState.Cop0[13], rowPart); break;
			case RowDataType::EPC: write(cpuState.Cop0[14], rowPart); break;
			default: ProcessSharedTag(rowPart, output, cpuState, ppuState, disassemblyInfo); break;
		}
	}
}

void N64TraceLogger::LogPpuState()
{
	_ppuState[_currentPos] = GetPpuState(_n64Console);
}

//---- RSP ----

N64RspTraceLogger::N64RspTraceLogger(Debugger* debugger, IDebugger* cpuDebugger, N64Console* console) : BaseTraceLogger(debugger, cpuDebugger, CpuType::N64Rsp)
{
	_n64Console = console;
}

RowDataType N64RspTraceLogger::GetFormatTagType(string& tag)
{
	RowDataType type;
	if(GetRegisterTag(tag, type)) {
		return type;
	}
	//Vectors: V00 to V31, like in the disassembly (V0 and V1 are registers of the other type)
	for(int i = 0; i < 32; i++) {
		if(tag == (i < 10 ? "V0" : "V") + std::to_string(i)) {
			return (RowDataType)((int)RowDataType::Vector0 + i);
		}
	}

	if(tag == "VCO") {
		return RowDataType::VCO;
	} else if(tag == "VCC") {
		return RowDataType::VCC;
	} else if(tag == "VCE") {
		return RowDataType::VCE;
	}
	return RowDataType::Text;
}

void N64RspTraceLogger::GetTraceRow(string& output, N64RspState& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo)
{
	for(RowPart& rowPart : _rowParts) {
		if(rowPart.DataType >= RowDataType::Mips0 && rowPart.DataType <= RowDataType::Mips31) {
			WriteIntValue(output, cpuState.R[(int)rowPart.DataType - (int)RowDataType::Mips0], rowPart);
			continue;
		} else if(rowPart.DataType >= RowDataType::Vector0 && rowPart.DataType <= RowDataType::Vector31) {
			string text;
			for(uint16_t value : cpuState.V[(int)rowPart.DataType - (int)RowDataType::Vector0]) {
				text += HexUtilities::ToHex(value);
			}
			WriteStringValue(output, text, rowPart);
			continue;
		}

		switch(rowPart.DataType) {
			case RowDataType::VCO: WriteIntValue(output, cpuState.VCO, rowPart); break;
			case RowDataType::VCC: WriteIntValue(output, cpuState.VCC, rowPart); break;
			case RowDataType::VCE: WriteIntValue(output, cpuState.VCE, rowPart); break;
			default: ProcessSharedTag(rowPart, output, cpuState, ppuState, disassemblyInfo); break;
		}
	}
}

void N64RspTraceLogger::LogPpuState()
{
	_ppuState[_currentPos] = GetPpuState(_n64Console);
}
