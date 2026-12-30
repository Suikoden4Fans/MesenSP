#include "pch.h"
#include "Dreamcast/Debugger/DreamcastDebugger.h"
#include "Dreamcast/Debugger/DreamcastTraceLogger.h"
#include "Dreamcast/Debugger/Sh4DisUtils.h"
#include "Dreamcast/DreamcastConsole.h"
#include "Dreamcast/Input/DreamcastController.h"
#include "MD/Debugger/Sh2DisUtils.h"
#include "NDS/Debugger/NdsDisUtils.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/ScriptManager.h"
#include "Shared/BaseControlManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"

DreamcastDebugger::DreamcastDebugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (DreamcastConsole*)debugger->GetConsole();
	_core = _console->GetCore();
	_cpuType = cpuType;
	_cpuMemoryType = DebugUtilities::GetCpuMemoryType(cpuType);
	_isSh4 = cpuType == CpuType::DreamcastSh4;

	_disassembler = debugger->GetDisassembler();
	_settings = _emu->GetSettings();

	if(_isSh4) {
		_sh4TraceLogger.reset(new DreamcastSh4TraceLogger(debugger, this, _console));
		_traceLogger = _sh4TraceLogger.get();
	} else {
		_arm7TraceLogger.reset(new DreamcastArm7TraceLogger(debugger, this, _console));
		_traceLogger = _arm7TraceLogger.get();
	}
	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, cpuType, nullptr));
	_step.reset(new StepRequest());
}

DreamcastDebugger::~DreamcastDebugger()
{
	//Nothing stays frozen when the debugger's windows are closed
	if(_isSh4) {
		for(int i = 1; i < (int)DreamcastMemoryId::Count; i++) {
			_core->SetFrozen((DreamcastMemoryId)i, 0, UINT32_MAX, false);
		}
	}
}

void DreamcastDebugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

//---- Hooks ----

bool DreamcastDebugger::NeedsAllInstructions()
{
	return (
		_traceLogger->IsEnabled() || _debugger->GetScriptManager()->HasCpuMemoryCallbacks() || _step->StepCount > 0 || (int)_step->BreakNeeded ||
		_step->HasScanlineBreakRequest() || _stepClock > 0);
}

void DreamcastDebugger::AddBreakpointRanges(MemoryOperationType type, vector<DreamcastAddressRange>& ranges)
{
	for(Breakpoint& breakpoint : _breakpointManager->GetBreakpoints(type)) {
		//(The addresses of the registers that are inside the processor are negative numbers in the breakpoints)
		int64_t start = (uint32_t)breakpoint.GetStartAddress();
		int64_t end = (uint32_t)breakpoint.GetEndAddress();
		if(breakpoint.GetMemoryType() != _cpuMemoryType) {
			//Part of a memory: its addresses are one after the other
			DreamcastMemoryId id = DreamcastConsole::GetMemoryId(breakpoint.GetMemoryType());
			start = DreamcastCore::GetRelativeAddress({ (int32_t)start, id });
			end = DreamcastCore::GetRelativeAddress({ (int32_t)end, id });
		}
		if(start >= 0 && end >= start) {
			ranges.push_back({ (uint32_t)start, (uint32_t)end });
		}
	}
}

//True when something that GetHooks uses has changed since the last time that it was called (the debugger's flags, which are only used
//from the next frame, aren't checked). Called after each instruction that the debugger sees: this must be fast.
bool DreamcastDebugger::HasNewHooks()
{
	return _hooksAll != NeedsAllInstructions() || _hooksBreakAddress != _step->BreakAddress || _hooksVersion != _breakpointManager->GetVersion();
}

void DreamcastDebugger::GetHooks(DreamcastHooks& hooks)
{
	_hooksAll = NeedsAllInstructions();
	_hooksBreakAddress = _step->BreakAddress;
	_hooksVersion = _breakpointManager->GetVersion();

	bool isNeeded = (_settings->CheckDebuggerFlag(_isSh4 ? DebuggerFlags::DreamcastSh4DebuggerEnabled : DebuggerFlags::DreamcastArm7DebuggerEnabled) ||
		_settings->CheckDebuggerFlag(DebuggerFlags::ProcessorToolsEnabled) || _breakpointManager->HasBreakpoints() || _step->BreakAddress >= 0 || _hooksAll);

	if(!_isSh4) {
		hooks.Sound = isNeeded;
	} else if(isNeeded) {
		hooks.Main = _hooksAll ? DreamcastHookMode::All : DreamcastHookMode::Selected;
		if(hooks.Main == DreamcastHookMode::Selected) {
			AddBreakpointRanges(MemoryOperationType::ExecOpCode, hooks.Instructions);
			AddBreakpointRanges(MemoryOperationType::Read, hooks.Reads);
			AddBreakpointRanges(MemoryOperationType::Write, hooks.Writes);
			if(_step->BreakAddress >= 0) {
				//Step over/step out
				hooks.Instructions.push_back({ (uint32_t)_step->BreakAddress, (uint32_t)_step->BreakAddress + 1 });
			}
		}
	}
}

//---- Instructions ----

uint8_t DreamcastDebugger::GetInstructionFlags()
{
	return _isSh4 ? Sh4DisUtils::GetFlags(_core->GetFpscr()) : 0;
}

uint32_t DreamcastDebugger::GetStackPointer()
{
	return _core->GetStackPointer(DreamcastConsole::GetCpuId(_cpuType));
}

void DreamcastDebugger::ProcessInstruction()
{
	const DreamcastInstruction& instruction = _console->GetInstruction(_cpuType);
	uint32_t pc = instruction.Address;

	AddressInfo addressInfo = _console->GetAbsoluteAddress(pc, _cpuType);
	MemoryOperationInfo operation(pc, instruction.OpCode, MemoryOperationType::ExecOpCode, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = GetCpuCycleCount();

	if(addressInfo.Address >= 0 && DebugUtilities::HasInstructions(addressInfo.Type)) {
		_disassembler->BuildCache(addressInfo, GetInstructionFlags(), _cpuType);
	}

	if(_isSh4) {
		ProcessSh4Instruction(pc);
	} else {
		ProcessArm7Instruction(addressInfo, pc);
	}
	SetPreviousInstruction(pc, instruction.OpCode);

	_step->ProcessCpuExec();
	ProcessTimeSteps();
	if(_isSh4) {
		if(_core->IsDelaySlot()) {
			//The jump is already half done: its program counter can't be changed, and other threads can't load a state
			AllowChangeProgramCounter = false;
		}
		_debugger->ProcessBreakConditions<2>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	} else {
		//(States can only be loaded between two instructions of the main processor)
		_debugger->ProcessBreakConditions<4>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	}

	if(!_core->IsFrameAborted() && _traceLogger->IsEnabled()) {
		//(A state was loaded while the debugger was stopped: this instruction won't be run)
		LogInstruction(operation, addressInfo);
	}
}

void DreamcastDebugger::ProcessSh4Instruction(uint32_t pc)
{
	_isCallDelaySlot = _core->IsDelaySlot() && Sh2DisUtils::IsJumpToSub((uint16_t)_prevOpCode);
	if(_step->BreakAddress == (int64_t)pc && _step->BreakStackPointer == (int64_t)GetStackPointer() && !_stepOverCall) {
		//Step over/step out: back from the function
		_step->Break(BreakSource::CpuStep);
	}
}

void DreamcastDebugger::ProcessArm7Instruction(AddressInfo& addressInfo, uint32_t pc)
{
	if(pc == _nextProgramCounter && _step->BreakAddress != (int64_t)pc) {
		return;
	}

	uint32_t returnPc = _prevProgramCounter + 4;
	bool isIndirectJump = NdsDisUtils::IsIndirectJump(_prevOpCode, 0);
	bool isCall = NdsDisUtils::IsJumpToSub(_prevOpCode, 0);
	if(isIndirectJump && !isCall) {
		//"MOV LR, PC" then a jump to the address in a register: LR is the address of the next instruction
		isCall = _core->GetArm7Registers().R[14] == returnPc;
	}

	if(isCall && pc != returnPc) {
		AddressInfo src = _console->GetAbsoluteAddress(_prevProgramCounter, _cpuType);
		AddressInfo ret = _console->GetAbsoluteAddress(returnPc, _cpuType);
		_callstackManager->Push(src, _prevProgramCounter, addressInfo, pc, ret, returnPc, 0, StackFrameFlags::None);
	} else if(isIndirectJump || NdsDisUtils::IsUnconditionalJump(_prevOpCode, 0) || NdsDisUtils::IsConditionalJump(_prevOpCode, 0)) {
		if(isIndirectJump && _callstackManager->IsReturnAddrMatch(pc)) {
			_callstackManager->Pop(addressInfo, pc, 0);
		}
		if(_step->BreakAddress == (int64_t)pc) {
			//Step over/step out: back from the function
			_step->Break(BreakSource::CpuStep);
		}
	}
}

//SH-4: called after a call or a return, and its delay slot
void DreamcastDebugger::ProcessJump(uint32_t source, uint16_t opCode, uint32_t destination)
{
	AddressInfo src = _console->GetAbsoluteAddress(source, _cpuType);
	AddressInfo dest = _console->GetAbsoluteAddress(destination, _cpuType);
	uint32_t sp = GetStackPointer();
	ResetPrevOpCode();
	uint32_t& knownJump = _knownJumps[(source >> 1) % _knownJumps.size()];
	if(knownJump != source) {
		//ProcessInstruction isn't always called for them
		knownJump = source;
		AddressInfo delaySlot = _console->GetAbsoluteAddress(source + 2, _cpuType);
		for(AddressInfo* instruction : { &src, &delaySlot }) {
			if(instruction->Address >= 0 && DebugUtilities::HasInstructions(instruction->Type)) {
				_disassembler->BuildCache(*instruction, GetInstructionFlags(), _cpuType);
			}
		}
	}

	if(Sh2DisUtils::IsReturnInstruction(opCode)) {
		_callstackManager->Pop(dest, destination, sp);
	} else if(destination != source + 4) {
		AddressInfo ret = _console->GetAbsoluteAddress(source + 4, _cpuType);
		_callstackManager->Push(src, source, dest, destination, ret, source + 4, sp, StackFrameFlags::None);
	}

	if(_stepOverCall) {
		_stepOverCall = false;
		_step->BreakStackPointer = sp;
	}
}

//These instructions are going to run without calling ProcessInstruction
void DreamcastDebugger::ProcessNewCode(uint32_t addr, uint32_t size, uint32_t fpscr)
{
	uint8_t flags = Sh4DisUtils::GetFlags(fpscr);
	for(uint32_t i = 0; i < size; i += Sh4DisUtils::GetOpSize()) {
		AddressInfo addressInfo = _console->GetAbsoluteAddress(addr + i, _cpuType);
		if(addressInfo.Address < 0 || !DebugUtilities::HasInstructions(addressInfo.Type)) {
			break;
		}
		_disassembler->BuildCache(addressInfo, flags, _cpuType);

		uint16_t opCode = _console->DebugRead(addr + i, _cpuType) | (_console->DebugRead(addr + i + 1, _cpuType) << 8);
		if(Sh4DisUtils::IsPairTransferSwitch(opCode)) {
			flags ^= Sh4DisUtils::PairTransfer;
		}
	}
}

void DreamcastDebugger::LogInstruction(MemoryOperationInfo& operation, AddressInfo& addressInfo)
{
	DisassemblyInfo disInfo = _disassembler->GetDisassemblyInfo(addressInfo, operation.Address, GetInstructionFlags(), _cpuType);
	if(_isSh4) {
		DreamcastSh4State state = _console->GetSh4State();
		_sh4TraceLogger->Log(state, disInfo, operation, addressInfo);
	} else {
		DreamcastArm7State state = _console->GetArm7State();
		_arm7TraceLogger->Log(state, disInfo, operation, addressInfo);
	}
}

void DreamcastDebugger::LogAccess(MemoryOperationInfo& operation, AddressInfo& addressInfo)
{
	if(_isSh4) {
		_sh4TraceLogger->LogNonExec(operation, addressInfo);
	} else {
		_arm7TraceLogger->LogNonExec(operation, addressInfo);
	}
}

template<uint8_t accessWidth>
void DreamcastDebugger::ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr, _cpuType);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;

	if(_traceLogger->IsEnabled()) {
		LogAccess(operation, addressInfo);
	}

	_instructionRunning = true;
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	_instructionRunning = false;
}

template<uint8_t accessWidth>
void DreamcastDebugger::ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr, _cpuType);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;

	_instructionRunning = true;
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	_instructionRunning = false;

	if(addressInfo.Address >= 0 && DebugUtilities::HasInstructions(addressInfo.Type)) {
		_disassembler->InvalidateCache(addressInfo, _cpuType);
	}

	if(_traceLogger->IsEnabled()) {
		LogAccess(operation, addressInfo);
	}
}

void DreamcastDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
	AddressInfo ret = _console->GetAbsoluteAddress(originalPc, _cpuType);
	AddressInfo dest = _console->GetAbsoluteAddress(currentPc, _cpuType);
	if(!_isSh4) {
		//If a call/return occurred just before the interrupt, it needs to be processed now
		ProcessArm7Instruction(ret, originalPc);
	}
	ResetPrevOpCode();

	//(Nothing is written to the stack: the state of the program is kept in registers)
	_callstackManager->Push(ret, originalPc, dest, currentPc, ret, originalPc, _isSh4 ? GetStackPointer() : 0, StackFrameFlags::Irq);
	_step->ProcessNmiIrq(forNmi);
}

void DreamcastDebugger::ProcessEndOfFrame(bool hasAllInstructions)
{
	AllowChangeProgramCounter = true;
	InstructionProgress.CurrentCycle = 0;
	_knownJumps = {}; //The program can change

	if(_stepFrameCount > 0) {
		_stepFrameCount--;
		if(_stepFrameCount == 0) {
			_step->Break(BreakSource::PpuStep);
		}
	}

	if(!hasAllInstructions || (!_isSh4 && !_core->GetArm7Registers().Enabled)) {
		//The end of the frame counts as an instruction when the debugger isn't called for the real ones
		_step->ProcessCpuExec();
	}

	if((int)_step->BreakNeeded) {
		_debugger->SleepUntilResume(_cpuType, _step->GetBreakSource());
	}
	if(_debugger->HasBreakRequest()) {
		_debugger->SleepUntilResume(_cpuType, BreakSource::Unspecified);
	}

	AllowChangeProgramCounter = false;
}

//---- Steps ----

void DreamcastDebugger::Run()
{
	_step.reset(new StepRequest());
	_stepClock = 0;
	_stepFrameCount = 0;
	_stepOverCall = false;
}

void DreamcastDebugger::Step(int32_t stepCount, StepType type)
{
	StepRequest step(type);
	_stepClock = 0;
	_stepFrameCount = 0;
	_stepOverCall = false;

	switch(type) {
		case StepType::Step: step.StepCount = stepCount; break;

		case StepType::StepOut:
			step.BreakAddress = _callstackManager->GetReturnAddress();
			step.BreakStackPointer = _callstackManager->GetReturnStackPointer();
			break;

		case StepType::StepOver:
			if(_isSh4 && (_isCallDelaySlot || Sh2DisUtils::IsJumpToSub((uint16_t)_prevOpCode))) {
				//(The debugger is stopped at the call, or at its delay slot)
				_stepOverCall = true;
				step.BreakAddress = _prevProgramCounter + (_isCallDelaySlot ? 2 : 4);
			} else if(!_isSh4 && NdsDisUtils::IsJumpToSub(_prevOpCode, 0)) {
				step.BreakAddress = _prevProgramCounter + 4;
			} else {
				step.StepCount = 1;
			}
			break;

		//These stop before the first instruction that is run after the given time
		case StepType::PpuStep: _stepClock = _core->GetCycleCount(DreamcastCpuId::Main) + (uint64_t)stepCount * _console->GetClocksPerLine() / DreamcastConsole::DotsPerLine; break;
		case StepType::PpuScanline: _stepClock = _core->GetCycleCount(DreamcastCpuId::Main) + (uint64_t)stepCount * _console->GetClocksPerLine(); break;

		case StepType::SpecificScanline:
			step.BreakScanline = stepCount;
			if(_console->GetPpuState().Scanline == (uint32_t)stepCount) {
				//Already on this line: stop on the one of the next frame (the position can be a few clocks away from the exact one)
				_stepClock = _core->GetCycleCount(DreamcastCpuId::Main) + _console->GetClocksPerLine() * 3 / 2;
			}
			break;

		//Stops at the end of a frame, when the picture is complete
		case StepType::PpuFrame: _stepFrameCount = stepCount; break;
	}

	_step.reset(new StepRequest(step));
}

void DreamcastDebugger::ProcessTimeSteps()
{
	if(_step->HasScanlineBreakRequest()) {
		if(_core->GetCycleCount(DreamcastCpuId::Main) >= _stepClock && _console->GetPpuState().Scanline == (uint32_t)_step->BreakScanline) {
			_step->Break(BreakSource::PpuStep);
		}
	} else if(_stepClock > 0 && _core->GetCycleCount(DreamcastCpuId::Main) >= _stepClock) {
		_stepClock = 0;
		_step->Break(BreakSource::PpuStep);
	}
}

//---- Frozen bytes ----

//The memory viewer adds the start of an unused part of the processor's memory to say which memory it shows
//(see GetFreezeAddressOffset in UI/Interop/MemoryTypeExtensions.cs). Other addresses are those of the processor.
bool DreamcastDebugger::GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count)
{
	count = end - start + 1;
	offset = start & 0x00FFFFFF;
	switch(start >> 24) {
		case 0xD0: type = MemoryType::DreamcastWorkRam; return true;
		case 0xD1: type = MemoryType::DreamcastVideoRam; return true;
		case 0xD2: type = MemoryType::DreamcastSoundRam; return true;
		case 0xD3: type = MemoryType::DreamcastFlash; return true;
		default: return false;
	}
}

void DreamcastDebugger::UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
{
	//The emulation thread uses the lists that are changed here
	DebugBreakHelper helper(_debugger);

	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->SetFrozen(DreamcastConsole::GetMemoryId(type), offset, count, freeze);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		if(absAddr.Address >= 0) {
			_core->SetFrozen(DreamcastConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, freeze);
		}
	}
}

void DreamcastDebugger::GetFrozenState(uint32_t start, uint32_t end, bool* outState)
{
	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->GetFrozen(DreamcastConsole::GetMemoryId(type), offset, count, outState);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		outState[addr - start] = false;
		if(absAddr.Address >= 0) {
			_core->GetFrozen(DreamcastConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, &outState[addr - start]);
		}
	}
}

DebuggerFeatures DreamcastDebugger::GetSupportedFeatures()
{
	DebuggerFeatures features = {};
	features.RunToIrq = true;
	features.StepOver = true;
	features.StepOut = true;
	features.CallStack = true;

	//Other threads (save states...) also use this to know if the console is stopped at a place where everything can be changed
	features.ChangeProgramCounter = AllowChangeProgramCounter;

	if(_isSh4) {
		features.CpuVectors[features.CpuVectorCount++] = { "BIOS", 0x00, VectorType::Direct };
		features.CpuVectors[features.CpuVectorCount++] = { "IP.BIN", 0x0C008300, VectorType::Direct };
		features.CpuVectors[features.CpuVectorCount++] = { "Game", 0x0C010000, VectorType::Direct };
		uint32_t vbr = _core->GetSh4Registers().VBR & 0x1FFFFFFF;
		features.CpuVectors[features.CpuVectorCount++] = { "Exception", vbr + 0x100, VectorType::Direct };
		features.CpuVectors[features.CpuVectorCount++] = { "Interrupt", vbr + 0x600, VectorType::Direct };
	} else {
		features.CpuVectors[features.CpuVectorCount++] = { "Reset", 0x00, VectorType::Direct };
		features.CpuVectors[features.CpuVectorCount++] = { "SWI", 0x08, VectorType::Direct };
		features.CpuVectors[features.CpuVectorCount++] = { "FIQ", 0x1C, VectorType::Direct };
	}
	return features;
}

void DreamcastDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
	if(!updateDebuggerOnly) {
		_core->SetProgramCounter(DreamcastConsole::GetCpuId(_cpuType), addr);
	}
	_console->UpdateInstructions();
	UpdatePreviousInstruction();
}

void DreamcastDebugger::UpdatePreviousInstruction()
{
	//The debugger isn't called again for the instruction where it is stopped
	const DreamcastInstruction& instruction = _console->GetInstruction(_cpuType);
	_isCallDelaySlot = false;
	SetPreviousInstruction(instruction.Address, instruction.OpCode);
}

void DreamcastDebugger::SetPreviousInstruction(uint32_t addr, uint32_t opCode)
{
	_prevProgramCounter = addr;
	_prevOpCode = opCode;
	_nextProgramCounter = addr + 4;
}

void DreamcastDebugger::ResetPrevOpCode()
{
	//The current instruction isn't the result of a jump
	_prevOpCode = 0;
	_isCallDelaySlot = false;
}

uint32_t DreamcastDebugger::GetProgramCounter(bool getInstPc)
{
	if(getInstPc && _instructionRunning) {
		return _prevProgramCounter;
	}
	return _core->GetProgramCounter(DreamcastConsole::GetCpuId(_cpuType));
}

uint64_t DreamcastDebugger::GetCpuCycleCount(bool forProfiler)
{
	return _core->GetCycleCount(DreamcastConsole::GetCpuId(_cpuType));
}

uint8_t DreamcastDebugger::GetCpuFlags(uint32_t addr)
{
	return GetInstructionFlags();
}

BaseEventManager* DreamcastDebugger::GetEventManager()
{
	return nullptr;
}

IAssembler* DreamcastDebugger::GetAssembler()
{
	return nullptr;
}

CallstackManager* DreamcastDebugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* DreamcastDebugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* DreamcastDebugger::GetTraceLogger()
{
	return _traceLogger;
}

void DreamcastDebugger::GetRomHeader(uint8_t* headerData, uint32_t& size)
{
	//The BIOS copies the start of the disc to $8C008000
	size = 0x100;
	for(uint32_t i = 0; i < size; i++) {
		headerData[i] = _console->DebugRead(0x0C008000 + i, CpuType::DreamcastSh4);
	}
}

BaseState& DreamcastDebugger::GetState()
{
	if(_isSh4) {
		_sh4State = _console->GetSh4State();
		return _sh4State;
	}
	_arm7State = _console->GetArm7State();
	return _arm7State;
}

void DreamcastDebugger::SetCpuState(BaseState& state)
{
	if(_isSh4) {
		_console->SetSh4State((DreamcastSh4State&)state);
	} else {
		_console->SetArm7State((DreamcastArm7State&)state);
	}
}

void DreamcastDebugger::GetPpuState(BaseState& state)
{
	(DreamcastPpuState&)state = _console->GetPpuState();
}

void DreamcastDebugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		shared_ptr<DreamcastController> controller = std::dynamic_pointer_cast<DreamcastController>(controlManager->GetControlDeviceByIndex(i));
		if(controller && inputOverrides[i].HasPressedButton()) {
			controller->SetBitValue(DreamcastController::Buttons::A, inputOverrides[i].A);
			controller->SetBitValue(DreamcastController::Buttons::B, inputOverrides[i].B);
			controller->SetBitValue(DreamcastController::Buttons::X, inputOverrides[i].X);
			controller->SetBitValue(DreamcastController::Buttons::Y, inputOverrides[i].Y);
			controller->SetBitValue(DreamcastController::Buttons::Start, inputOverrides[i].Start);
			controller->SetBitValue(DreamcastController::Buttons::Up, inputOverrides[i].Up);
			controller->SetBitValue(DreamcastController::Buttons::Down, inputOverrides[i].Down);
			controller->SetBitValue(DreamcastController::Buttons::Left, inputOverrides[i].Left);
			controller->SetBitValue(DreamcastController::Buttons::Right, inputOverrides[i].Right);
			controller->SetAnalogValue(DreamcastController::AnalogInput::TriggerL, inputOverrides[i].L ? 255 : 0);
			controller->SetAnalogValue(DreamcastController::AnalogInput::TriggerR, inputOverrides[i].R ? 255 : 0);
		}
	}
	controlManager->RefreshHubState();
}

template void DreamcastDebugger::ProcessRead<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void DreamcastDebugger::ProcessRead<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void DreamcastDebugger::ProcessRead<4>(uint32_t addr, uint32_t value, MemoryOperationType type);

template void DreamcastDebugger::ProcessWrite<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void DreamcastDebugger::ProcessWrite<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void DreamcastDebugger::ProcessWrite<4>(uint32_t addr, uint32_t value, MemoryOperationType type);
