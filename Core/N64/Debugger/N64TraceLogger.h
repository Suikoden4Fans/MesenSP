#pragma once
#include "pch.h"
#include "Debugger/BaseTraceLogger.h"
#include "N64/N64Types.h"

class DisassemblyInfo;
class Debugger;
class N64Console;

//Main processor
class N64TraceLogger final : public BaseTraceLogger<N64TraceLogger, N64CpuState>
{
private:
	N64Console* _n64Console = nullptr;

protected:
	RowDataType GetFormatTagType(string& tag) override;

public:
	N64TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, N64Console* console);

	void GetTraceRow(string& output, N64CpuState& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo);
	void LogPpuState();

	__forceinline uint32_t GetProgramCounter(N64CpuState& state) { return (uint32_t)state.PC; }
	__forceinline uint64_t GetCycleCount(N64CpuState& state) { return state.CycleCount; }
	__forceinline uint8_t GetStackPointer(N64CpuState& state) { return (uint8_t)state.R[29]; }
};

class N64RspTraceLogger final : public BaseTraceLogger<N64RspTraceLogger, N64RspState>
{
private:
	N64Console* _n64Console = nullptr;

protected:
	RowDataType GetFormatTagType(string& tag) override;

public:
	N64RspTraceLogger(Debugger* debugger, IDebugger* cpuDebugger, N64Console* console);

	void GetTraceRow(string& output, N64RspState& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo);
	void LogPpuState();

	__forceinline uint32_t GetProgramCounter(N64RspState& state) { return state.PC; }
	__forceinline uint64_t GetCycleCount(N64RspState& state) { return state.CycleCount; }
	__forceinline uint8_t GetStackPointer(N64RspState& state) { return 0xFF; } //(The programs don't have a stack: no indentation)
};
