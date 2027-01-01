#include "pch.h"
#include "Arcade/Debugger/ArcadeTraceLogger.h"
#include "Arcade/ArcadeBoard.h"
#include "Arcade/ArcadeConsole.h"
#include "Shared/CpuType.h"

static TraceLogPpuState GetPpuState(ArcadeConsole* console)
{
	ArcadeBoard* board = console->GetBoard();
	return { board->GetCycle(), board->GetCycle(), (int32_t)board->GetScanline(), board->GetFrameCount() };
}

ArcadeM68kTraceLogger::ArcadeM68kTraceLogger(Debugger* debugger, IDebugger* cpuDebugger, ArcadeConsole* console) : MdM68kTraceLogger(debugger, cpuDebugger, nullptr, CpuType::ArcadeM68k)
{
	_console = console;
}

void ArcadeM68kTraceLogger::LogPpuState()
{
	_ppuState[_currentPos] = GetPpuState(_console);
}

ArcadeZ80TraceLogger::ArcadeZ80TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, ArcadeConsole* console) : MdZ80TraceLogger(debugger, cpuDebugger, nullptr, CpuType::ArcadeZ80)
{
	_console = console;
}

void ArcadeZ80TraceLogger::LogPpuState()
{
	_ppuState[_currentPos] = GetPpuState(_console);
}
