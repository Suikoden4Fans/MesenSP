#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/IDebugger.h"
#include "MD/MdTypes.h"

class ArcadeBoard;
class ArcadeConsole;
class ArcadeM68k;
class ArcadeM68kTraceLogger;
class ArcadeZ80;
class ArcadeZ80TraceLogger;
class BreakpointManager;
class CallstackManager;
class CodeDataLogger;
class Debugger;
class Disassembler;
class EmuSettings;
class Emulator;
class MemoryAccessCounter;

enum class MemoryOperationType;

//Debugger of one of the two processors of an arcade board (CpuType::ArcadeM68k or CpuType::ArcadeZ80)
class ArcadeDebugger final : public IDebugger
{
private:
	Debugger* _debugger = nullptr;
	Emulator* _emu = nullptr;
	EmuSettings* _settings = nullptr;
	Disassembler* _disassembler = nullptr;
	MemoryAccessCounter* _memoryAccessCounter = nullptr;

	ArcadeConsole* _console = nullptr;
	ArcadeBoard* _board = nullptr;
	ArcadeM68k* _cpu = nullptr;
	ArcadeZ80* _soundCpu = nullptr;

	CpuType _cpuType;
	MemoryType _cpuMemoryType;
	MemoryType _romType;
	bool _isM68k = false;

	unique_ptr<CallstackManager> _callstackManager;
	unique_ptr<CodeDataLogger> _codeDataLogger;
	unique_ptr<BreakpointManager> _breakpointManager;
	unique_ptr<ArcadeM68kTraceLogger> _m68kTraceLogger; //One of these 2
	unique_ptr<ArcadeZ80TraceLogger> _z80TraceLogger;
	ITraceLogger* _traceLogger = nullptr;

	MdM68kState _m68kState = {};

	uint16_t _prevOpCode = 0;
	uint32_t _prevStackPointer = 0;
	uint32_t _prevProgramCounter = 0;
	uint8_t _prevOpSize = 0;

	//Steps that aren't a number of instructions
	uint64_t _stepClock = 0;
	int32_t _stepFrameCount = 0;
	StepRequest _noStep;

	string _cdlFile;

	uint32_t GetCurrentPc();
	uint32_t GetStackPointer();
	uint8_t GetOpSize(uint16_t opCode, uint32_t pc);
	uint16_t ReadOpCode(uint32_t pc);
	bool IsJumpToSub(uint16_t opCode);
	bool IsReturn(uint16_t opCode);
	void ProcessCallStackUpdates(AddressInfo& destAddr, uint32_t destPc, uint32_t sp);
	void ProcessTimeSteps();

	//The steps stop at the start of an instruction, except for the single cycles. When a window needs the debugger at this moment, they have to wait for the
	//next instruction (see Debugger::SleepUntilResume).
	StepRequest& GetAccessStep() { return _step->BreakNeeded == BreakType::User && _step->Type != StepType::CpuCycleStep ? _noStep : *_step; }
	uint64_t GetClock();
	AddressInfo GetAbsoluteAddress(uint32_t addr);

public:
	ArcadeDebugger(Debugger* debugger, CpuType cpuType);
	~ArcadeDebugger();

	void Reset() override;

	void ProcessInstruction();
	template<uint8_t accessWidth> void ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type);
	template<uint8_t accessWidth> void ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type);
	void ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi) override;
	void ProcessEndOfFrame();

	void Run() override;
	void Step(int32_t stepCount, StepType type) override;
	StepBackConfig GetStepBackConfig() override;

	void ProcessInputOverrides(DebugControllerState inputOverrides[8]) override;

	void SetProgramCounter(uint32_t addr, bool updateDebuggerOnly = false) override;
	uint32_t GetProgramCounter(bool getInstPc) override;
	uint64_t GetCpuCycleCount(bool forProfiler = false) override;
	void ResetPrevOpCode() override;

	DebuggerFeatures GetSupportedFeatures() override;

	BaseEventManager* GetEventManager() override { return nullptr; }
	IAssembler* GetAssembler() override { return nullptr; }
	CallstackManager* GetCallstackManager() override;
	BreakpointManager* GetBreakpointManager() override;
	ITraceLogger* GetTraceLogger() override;
	ISerializable* GetSerializableCpu() override;

	BaseState& GetState() override;
	void SetCpuState(BaseState& state);
	void GetPpuState(BaseState& state) override;
};
