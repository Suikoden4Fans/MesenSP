#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/IDebugger.h"
#include "PSX/PsxTypes.h"

class Disassembler;
class Debugger;
class CallstackManager;
class MemoryAccessCounter;
class BreakpointManager;
class EmuSettings;
class Emulator;
class PsxConsole;
class PsxCore;
class PsxTraceLogger;

//The addresses are those of DebugUtilities::GetPsxPosition
class PsxDebugger final : public IDebugger
{
private:
	Debugger* _debugger = nullptr;
	Emulator* _emu = nullptr;
	PsxConsole* _console = nullptr;
	PsxCore* _core = nullptr;
	Disassembler* _disassembler = nullptr;
	MemoryAccessCounter* _memoryAccessCounter = nullptr;
	EmuSettings* _settings = nullptr;

	unique_ptr<CallstackManager> _callstackManager;
	unique_ptr<BreakpointManager> _breakpointManager;
	unique_ptr<PsxTraceLogger> _traceLogger;

	PsxCpuState _state = {};

	uint32_t _prevOpCode = 0;
	uint32_t _prevProgramCounter = 0;

	//Calls and returns are complete after the instruction that follows them (delay slot)
	bool _callPending = false;
	bool _returnPending = false;
	uint32_t _callSource = 0;

	//Stopped by a memory access: the current instruction isn't complete
	bool _instructionRunning = false;

	//Step over a call: the stack pointer is only known at the start of the function
	bool _stepOverCall = false;

	//Steps that aren't a number of instructions
	uint64_t _stepClock = 0;
	int32_t _stepFrameCount = 0;

	uint32_t _breakpointVersion = 0;

	void PushCall(uint32_t source, AddressInfo& destAddr, uint32_t destPc, uint32_t returnStackPointer);
	void ProcessCallStackUpdates(AddressInfo& destAddr, uint32_t destPc, uint32_t sp);
	void ProcessTimeSteps();
	void SetPreviousInstruction(uint32_t addr, uint32_t opCode);

	//Which instructions the engine must show (see PsxInstructionNeeds)
	bool NeedAllInstructions();
	bool NeedInstruction(uint32_t addr, uint32_t opCode, AddressInfo& addressInfo);
	void ProcessChanges();

	//Splits an address used by the "freeze" functions of the memory viewer
	bool GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count);

public:
	PsxDebugger(Debugger* debugger);
	~PsxDebugger();

	void Reset() override;

	void ProcessInstruction();
	void ProcessInstructionCount(uint32_t addr, uint32_t count);
	void UpdatePreviousInstruction();
	template<uint8_t accessWidth> void ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type);
	template<uint8_t accessWidth> void ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type);
	void ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi) override;
	void ProcessEndOfFrame(bool hasInstructionHooks);

	void Run() override;
	void Step(int32_t stepCount, StepType type) override;
	StepBackConfig GetStepBackConfig() override;

	void UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze) override;
	void GetFrozenState(uint32_t start, uint32_t end, bool* outState) override;

	void ProcessInputOverrides(DebugControllerState inputOverrides[8]) override;

	void SetProgramCounter(uint32_t addr, bool updateDebuggerOnly = false) override;
	uint32_t GetProgramCounter(bool getInstPc) override;
	uint64_t GetCpuCycleCount(bool forProfiler = false) override;
	void ResetPrevOpCode() override;

	DebuggerFeatures GetSupportedFeatures() override;

	BaseEventManager* GetEventManager() override;
	IAssembler* GetAssembler() override;
	CallstackManager* GetCallstackManager() override;
	BreakpointManager* GetBreakpointManager() override;
	ITraceLogger* GetTraceLogger() override;

	BaseState& GetState() override;
	void SetCpuState(PsxCpuState& state);
	void GetPpuState(BaseState& state) override;

	//One of the 32 registers of the processor
	uint32_t GetRegister(int reg);
};
