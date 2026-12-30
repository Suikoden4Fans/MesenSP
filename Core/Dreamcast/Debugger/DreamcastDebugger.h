#pragma once
#include <array>
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/IDebugger.h"
#include "Dreamcast/DreamcastTypes.h"
#include "Flycast/Interface/DreamcastCore.h"

class Disassembler;
class Debugger;
class CallstackManager;
class BreakpointManager;
class EmuSettings;
class Emulator;
class DreamcastConsole;
class DreamcastCore;
class DreamcastSh4TraceLogger;
class DreamcastArm7TraceLogger;

//Used by both processors (SH-4 and the sound processor, an ARM7).
//
//The main processor is too fast to call the debugger before each instruction: unless something needs all of them (steps, trace logger,
//scripts), it's only called for the calls and the returns, and for what the breakpoints use (see GetHooks).
class DreamcastDebugger final : public IDebugger
{
private:
	Debugger* _debugger = nullptr;
	Emulator* _emu = nullptr;
	DreamcastConsole* _console = nullptr;
	DreamcastCore* _core = nullptr;
	Disassembler* _disassembler = nullptr;
	EmuSettings* _settings = nullptr;

	CpuType _cpuType;
	MemoryType _cpuMemoryType;
	bool _isSh4 = false;

	unique_ptr<CallstackManager> _callstackManager;
	unique_ptr<BreakpointManager> _breakpointManager;
	//Concrete types: ITraceLogger has no virtual destructor
	unique_ptr<DreamcastSh4TraceLogger> _sh4TraceLogger;
	unique_ptr<DreamcastArm7TraceLogger> _arm7TraceLogger;
	ITraceLogger* _traceLogger = nullptr; //The one that is used

	DreamcastSh4State _sh4State = {};
	DreamcastArm7State _arm7State = {};

	uint32_t _prevOpCode = 0;
	uint32_t _prevProgramCounter = 0;
	uint32_t _nextProgramCounter = 0; //ARM7: address of the instruction after the previous one

	//SH-4: the previous instruction is the delay slot of a call
	bool _isCallDelaySlot = false;

	//SH-4: addresses of the last calls and returns that are already in the disassembly
	std::array<uint32_t, 4096> _knownJumps = {};

	//Stopped by a memory access: the current instruction isn't complete
	bool _instructionRunning = false;

	//Step over a call: the stack pointer is only known at the start of the function
	bool _stepOverCall = false;

	//Steps that aren't a number of instructions
	uint64_t _stepClock = 0;
	int32_t _stepFrameCount = 0;

	//What was used the last time in GetHooks
	bool _hooksAll = false;
	int64_t _hooksBreakAddress = -1;
	uint32_t _hooksVersion = 0;

	uint8_t GetInstructionFlags();
	uint32_t GetStackPointer();
	void ProcessSh4Instruction(uint32_t pc);
	void ProcessArm7Instruction(AddressInfo& addressInfo, uint32_t pc);
	void ProcessTimeSteps();
	void SetPreviousInstruction(uint32_t addr, uint32_t opCode);
	void LogInstruction(MemoryOperationInfo& operation, AddressInfo& addressInfo);
	void LogAccess(MemoryOperationInfo& operation, AddressInfo& addressInfo);

	bool NeedsAllInstructions();
	void AddBreakpointRanges(MemoryOperationType type, vector<DreamcastAddressRange>& ranges);

	//Splits an address used by the "freeze" functions of the memory viewer
	bool GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count);

public:
	DreamcastDebugger(Debugger* debugger, CpuType cpuType);
	~DreamcastDebugger();

	void Reset() override;

	//What this debugger needs to see
	void GetHooks(DreamcastHooks& hooks);
	bool HasNewHooks();

	void ProcessInstruction();
	void UpdatePreviousInstruction();
	void ProcessJump(uint32_t source, uint16_t opCode, uint32_t destination);
	void ProcessNewCode(uint32_t addr, uint32_t size, uint32_t fpscr);
	template<uint8_t accessWidth> void ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type);
	template<uint8_t accessWidth> void ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type);
	void ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi) override;
	void ProcessEndOfFrame(bool hasAllInstructions);

	void Run() override;
	void Step(int32_t stepCount, StepType type) override;

	void UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze) override;
	void GetFrozenState(uint32_t start, uint32_t end, bool* outState) override;

	void ProcessInputOverrides(DebugControllerState inputOverrides[8]) override;

	void SetProgramCounter(uint32_t addr, bool updateDebuggerOnly = false) override;
	uint32_t GetProgramCounter(bool getInstPc) override;
	uint64_t GetCpuCycleCount(bool forProfiler = false) override;
	uint8_t GetCpuFlags(uint32_t addr) override;
	void ResetPrevOpCode() override;

	DebuggerFeatures GetSupportedFeatures() override;

	BaseEventManager* GetEventManager() override;
	IAssembler* GetAssembler() override;
	CallstackManager* GetCallstackManager() override;
	BreakpointManager* GetBreakpointManager() override;
	ITraceLogger* GetTraceLogger() override;

	void GetRomHeader(uint8_t* headerData, uint32_t& size) override;

	BaseState& GetState() override;
	void SetCpuState(BaseState& state);
	void GetPpuState(BaseState& state) override;
};
