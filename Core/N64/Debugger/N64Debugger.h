#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/IDebugger.h"
#include "N64/N64Types.h"

class Disassembler;
class Debugger;
class CallstackManager;
class MemoryAccessCounter;
class BreakpointManager;
class EmuSettings;
class Emulator;
class N64Console;
class N64Core;

//Each of the 2 processors has its own debugger
class N64Debugger final : public IDebugger
{
private:
	Debugger* _debugger = nullptr;
	Emulator* _emu = nullptr;
	N64Console* _console = nullptr;
	N64Core* _core = nullptr;
	Disassembler* _disassembler = nullptr;
	MemoryAccessCounter* _memoryAccessCounter = nullptr;
	EmuSettings* _settings = nullptr;
	CpuType _cpuType;

	unique_ptr<CallstackManager> _callstackManager;
	unique_ptr<BreakpointManager> _breakpointManager;

	N64CpuState _state = {};
	N64RspState _rspState = {};

	int32_t _stepFrameCount = 0;

	//Splits an address used by the "freeze" functions of the memory viewer
	bool GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count);

public:
	N64Debugger(Debugger* debugger, CpuType cpuType);
	~N64Debugger();

	void Reset() override;

	void ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi) override;
	void ProcessEndOfFrame();

	void Run() override;
	void Step(int32_t stepCount, StepType type) override;

	void UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze) override;
	void GetFrozenState(uint32_t start, uint32_t end, bool* outState) override;

	void ProcessInputOverrides(DebugControllerState inputOverrides[8]) override;

	void SetProgramCounter(uint32_t addr, bool updateDebuggerOnly = false) override;
	uint32_t GetProgramCounter(bool getInstPc) override;
	uint64_t GetCpuCycleCount(bool forProfiler = false) override;

	DebuggerFeatures GetSupportedFeatures() override;

	BaseEventManager* GetEventManager() override;
	IAssembler* GetAssembler() override;
	CallstackManager* GetCallstackManager() override;
	BreakpointManager* GetBreakpointManager() override;
	ITraceLogger* GetTraceLogger() override;

	BaseState& GetState() override;
	void GetPpuState(BaseState& state) override;
};
