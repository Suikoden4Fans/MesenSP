#include "pch.h"
#include "Dreamcast/Debugger/DreamcastTraceLogger.h"
#include "Dreamcast/DreamcastConsole.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugTypes.h"

static bool GetRegisterTag(string& tag, const char* prefix, RowDataType first, RowDataType& result)
{
	for(int i = 0; i < 16; i++) {
		if(tag == prefix + std::to_string(i)) {
			result = (RowDataType)((int)first + i);
			return true;
		}
	}
	return false;
}

static TraceLogPpuState GetPpuState(DreamcastConsole* console)
{
	DreamcastPpuState ppu = console->GetPpuState();
	return { ppu.Cycle, ppu.Cycle, (int32_t)ppu.Scanline, ppu.FrameCount };
}

//---- SH-4 ----

DreamcastSh4TraceLogger::DreamcastSh4TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, DreamcastConsole* console) : BaseTraceLogger(debugger, cpuDebugger, CpuType::DreamcastSh4)
{
	_console = console;
}

RowDataType DreamcastSh4TraceLogger::GetFormatTagType(string& tag)
{
	RowDataType result;
	if(GetRegisterTag(tag, "R", RowDataType::R0, result) || GetRegisterTag(tag, "FR", RowDataType::FR0, result)) {
		return result;
	} else if(tag == "SR") {
		return RowDataType::SR;
	} else if(tag == "SP") {
		return RowDataType::SP;
	} else if(tag == "PS") {
		return RowDataType::PS;
	} else if(tag == "PR") {
		return RowDataType::PR;
	} else if(tag == "FPUL") {
		return RowDataType::FPUL;
	}
	return RowDataType::Text;
}

void DreamcastSh4TraceLogger::GetTraceRow(string& output, DreamcastSh4State& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo)
{
	//SR flags: M Q S T
	constexpr char activeStatusLetters[4] = { 'M', 'Q', 'S', 'T' };
	constexpr char inactiveStatusLetters[4] = { 'm', 'q', 's', 't' };
	for(RowPart& rowPart : _rowParts) {
		if(rowPart.DataType >= RowDataType::R0 && rowPart.DataType <= RowDataType::R15) {
			WriteIntValue(output, cpuState.R[(int)rowPart.DataType - (int)RowDataType::R0], rowPart);
			continue;
		} else if(rowPart.DataType >= RowDataType::FR0 && rowPart.DataType <= RowDataType::FR15) {
			uint32_t bits = cpuState.FR[(int)rowPart.DataType - (int)RowDataType::FR0];
			if(rowPart.DisplayInHex) {
				WriteIntValue(output, bits, rowPart);
			} else {
				float value;
				memcpy(&value, &bits, sizeof(value));
				char text[32];
				snprintf(text, sizeof(text), "%.7g", value);
				WriteStringValue(output, text, rowPart);
			}
			continue;
		}

		switch(rowPart.DataType) {
			case RowDataType::SR: WriteIntValue(output, cpuState.SR, rowPart); break;
			case RowDataType::SP: WriteIntValue(output, cpuState.R[15], rowPart); break;
			case RowDataType::PR: WriteIntValue(output, cpuState.PR, rowPart); break;
			case RowDataType::FPUL: WriteIntValue(output, cpuState.FPUL, rowPart); break;
			case RowDataType::PS: {
				uint8_t flags = (uint8_t)(((cpuState.SR >> 9) & 1) << 3 | ((cpuState.SR >> 8) & 1) << 2 | ((cpuState.SR >> 1) & 1) << 1 | (cpuState.SR & 1));
				GetStatusFlag(activeStatusLetters, inactiveStatusLetters, output, flags, rowPart, 4);
				break;
			}
			default: ProcessSharedTag(rowPart, output, cpuState, ppuState, disassemblyInfo); break;
		}
	}
}

void DreamcastSh4TraceLogger::LogPpuState()
{
	_ppuState[_currentPos] = GetPpuState(_console);
}

//---- ARM7 ----

DreamcastArm7TraceLogger::DreamcastArm7TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, DreamcastConsole* console) : BaseTraceLogger(debugger, cpuDebugger, CpuType::DreamcastArm7)
{
	_console = console;
}

RowDataType DreamcastArm7TraceLogger::GetFormatTagType(string& tag)
{
	RowDataType result;
	if(GetRegisterTag(tag, "R", RowDataType::R0, result)) {
		return result;
	} else if(tag == "CPSR") {
		return RowDataType::CPSR;
	} else if(tag == "Mode") {
		return RowDataType::Mode;
	}
	return RowDataType::Text;
}

void DreamcastArm7TraceLogger::GetTraceRow(string& output, DreamcastArm7State& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo)
{
	for(RowPart& rowPart : _rowParts) {
		if(rowPart.DataType >= RowDataType::R0 && rowPart.DataType <= RowDataType::R15) {
			WriteIntValue(output, cpuState.R[(int)rowPart.DataType - (int)RowDataType::R0], rowPart);
			continue;
		}

		switch(rowPart.DataType) {
			case RowDataType::CPSR: {
				if(rowPart.DisplayInHex) {
					WriteIntValue(output, cpuState.CPSR, rowPart);
				} else {
					//Bits 31 to 28 (flags), then 6 and 7 (interrupts)
					static constexpr char activeLetters[6] = { 'N', 'Z', 'C', 'V', 'F', 'I' };
					static constexpr char inactiveLetters[6] = { 'n', 'z', 'c', 'v', 'f', 'i' };
					uint32_t flags = ((cpuState.CPSR >> 28) << 2) | ((cpuState.CPSR >> 5) & 0x02) | ((cpuState.CPSR >> 7) & 0x01);
					GetStatusFlag(activeLetters, inactiveLetters, output, flags, rowPart, 6);
				}
				break;
			}

			case RowDataType::Mode: {
				string mode = "???";
				switch(cpuState.CPSR & 0x1F) {
					case 0x10: mode = "USR"; break;
					case 0x11: mode = "FIQ"; break;
					case 0x12: mode = "IRQ"; break;
					case 0x13: mode = "SVC"; break;
					case 0x17: mode = "ABT"; break;
					case 0x1B: mode = "UND"; break;
					case 0x1F: mode = "SYS"; break;
				}
				WriteStringValue(output, mode, rowPart);
				break;
			}

			default: ProcessSharedTag(rowPart, output, cpuState, ppuState, disassemblyInfo); break;
		}
	}
}

void DreamcastArm7TraceLogger::LogPpuState()
{
	_ppuState[_currentPos] = GetPpuState(_console);
}
