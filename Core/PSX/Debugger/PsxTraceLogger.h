#pragma once
#include "pch.h"
#include "Debugger/BaseTraceLogger.h"
#include "PSX/PsxTypes.h"

class DisassemblyInfo;
class Debugger;
class PsxConsole;

class PsxTraceLogger final : public BaseTraceLogger<PsxTraceLogger, PsxCpuState>
{
private:
	PsxConsole* _psxConsole = nullptr;

protected:
	RowDataType GetFormatTagType(string& tag) override;

public:
	PsxTraceLogger(Debugger* debugger, IDebugger* cpuDebugger, PsxConsole* console);

	void GetTraceRow(string& output, PsxCpuState& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo);
	void LogPpuState();

	//Without the difference between the memory with and without the cache
	__forceinline uint32_t GetProgramCounter(PsxCpuState& state) { return DebugUtilities::GetPsxAddress(DebugUtilities::GetPsxPosition(state.PC)); }
	__forceinline uint64_t GetCycleCount(PsxCpuState& state) { return state.CycleCount; }
	__forceinline uint8_t GetStackPointer(PsxCpuState& state) { return (uint8_t)state.R[29]; }
};
