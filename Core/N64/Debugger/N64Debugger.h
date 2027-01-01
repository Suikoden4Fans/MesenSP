#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/IDebugger.h"
#include "N64/N64Types.h"

class Disassembler;
class Debugger;
class CallstackManager;
class BreakpointManager;
class EmuSettings;
class Emulator;
class N64Console;
class N64Core;
class N64TraceLogger;
class N64RspTraceLogger;

//Each of the 2 processors has its own debugger. The addresses are those of DebugUtilities::GetN64Position, and $0000 to $1FFF for the RSP.
class N64Debugger final : public IDebugger
{
private:
	Debugger* _debugger = nullptr;
	Emulator* _emu = nullptr;
	N64Console* _console = nullptr;
	N64Core* _core = nullptr;
	Disassembler* _disassembler = nullptr;
	EmuSettings* _settings = nullptr;

	CpuType _cpuType;
	MemoryType _cpuMemoryType;
	bool _isRsp;

	unique_ptr<CallstackManager> _callstackManager;
	unique_ptr<BreakpointManager> _breakpointManager;
	unique_ptr<N64TraceLogger> _traceLogger; //One of these 2
	unique_ptr<N64RspTraceLogger> _rspTraceLogger;

	N64CpuState _state = {};
	N64RspState _rspState = {};

	uint32_t _prevOpCode = 0;
	uint32_t _prevProgramCounter = 0;
	bool _prevIsDelaySlot = false;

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
	void LogInstruction(uint32_t pc, MemoryOperationInfo& operation, AddressInfo& addressInfo);
	void LogAccess(MemoryOperationInfo& operation, AddressInfo& addressInfo);

	//Which instructions the engine must show (see N64InstructionNeeds)
	bool NeedAllInstructions();
	bool NeedInstruction(uint32_t addr, uint32_t opCode, AddressInfo& addressInfo);

	//Splits an address used by the "freeze" functions of the memory viewer
	bool GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count);

public:
	N64Debugger(Debugger* debugger, CpuType cpuType);
	~N64Debugger();

	void Reset() override;

	void ProcessInstruction();
	void UpdatePreviousInstruction();
	template<uint8_t accessWidth> void ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type);
	template<uint8_t accessWidth> void ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type);
	void ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi) override;
	void ProcessEndOfFrame(bool hasInstructionHooks);

	//The debugger can have been stopped before this: the user may have added a breakpoint, or started a step
	void ProcessChanges();
	bool NeedAccesses();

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
	void SetCpuState(BaseState& state);
	void GetPpuState(BaseState& state) override;

	//The 32 lower bits of one of the 32 registers of the processor
	uint32_t GetRegister(int reg);
	uint32_t GetStackPointer();
};
