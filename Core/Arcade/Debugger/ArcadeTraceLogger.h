#pragma once
#include "pch.h"
#include "MD/Debugger/MdTraceLogger.h"

class ArcadeConsole;

//The same processors as the Mega Drive
class ArcadeM68kTraceLogger final : public MdM68kTraceLogger
{
private:
	ArcadeConsole* _console = nullptr;

public:
	ArcadeM68kTraceLogger(Debugger* debugger, IDebugger* cpuDebugger, ArcadeConsole* console);

	void LogPpuState() override;
};

class ArcadeZ80TraceLogger final : public MdZ80TraceLogger
{
private:
	ArcadeConsole* _console = nullptr;

public:
	ArcadeZ80TraceLogger(Debugger* debugger, IDebugger* cpuDebugger, ArcadeConsole* console);

	void LogPpuState() override;
};
