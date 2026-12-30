#pragma once
#include "pch.h"
#include "Debugger/BaseTraceLogger.h"
#include "Dreamcast/DreamcastTypes.h"

class DisassemblyInfo;
class Debugger;
class DreamcastConsole;

class DreamcastSh4TraceLogger final : public BaseTraceLogger<DreamcastSh4TraceLogger, DreamcastSh4State>
{
private:
	DreamcastConsole* _console = nullptr;

protected:
	RowDataType GetFormatTagType(string& tag) override;

public:
	DreamcastSh4TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, DreamcastConsole* console);

	void GetTraceRow(string& output, DreamcastSh4State& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo);
	void LogPpuState();

	__forceinline uint32_t GetProgramCounter(DreamcastSh4State& state) { return state.PC; }
	__forceinline uint64_t GetCycleCount(DreamcastSh4State& state) { return state.CycleCount; }
	__forceinline uint8_t GetStackPointer(DreamcastSh4State& state) { return (uint8_t)state.R[15]; }
};

class DreamcastArm7TraceLogger final : public BaseTraceLogger<DreamcastArm7TraceLogger, DreamcastArm7State>
{
private:
	DreamcastConsole* _console = nullptr;

protected:
	RowDataType GetFormatTagType(string& tag) override;

public:
	DreamcastArm7TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, DreamcastConsole* console);

	void GetTraceRow(string& output, DreamcastArm7State& cpuState, TraceLogPpuState& ppuState, DisassemblyInfo& disassemblyInfo);
	void LogPpuState();

	__forceinline uint32_t GetProgramCounter(DreamcastArm7State& state) { return state.R[15]; }
	__forceinline uint64_t GetCycleCount(DreamcastArm7State& state) { return state.CycleCount; }
	__forceinline uint8_t GetStackPointer(DreamcastArm7State& state) { return (uint8_t)state.R[13]; }
};
