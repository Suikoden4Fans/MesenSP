#include "pch.h"
#include "N64/Debugger/N64Debugger.h"
#include "N64/Debugger/N64DisUtils.h"
#include "N64/Debugger/N64TraceLogger.h"
#include "N64/N64Console.h"
#include "N64/Input/N64Controller.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/ScriptManager.h"
#include "Shared/BaseControlManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"

//An exception at an address that the virtual memory doesn't have yet: the game's handler adds it
static constexpr uint32_t UnknownAddress = 0x7FFFFFFF;

static constexpr uint32_t ClocksPerLine = 11917; //PAL: 11999

//The call stack changes after these instructions
static bool IsCallStackInstruction(uint32_t opCode, CpuType cpuType)
{
	return N64DisUtils::IsJumpToSub(opCode, cpuType) || N64DisUtils::IsReturnInstruction(opCode) || N64DisUtils::IsReturnFromException(opCode, cpuType) || N64DisUtils::IsSystemCall(opCode, cpuType);
}

//Address where a function returns: the 2 instructions of the call were run
static uint32_t GetReturnAddress(uint32_t source)
{
	return source + N64DisUtils::GetOpSize() * 2;
}

N64Debugger::N64Debugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (N64Console*)debugger->GetConsole();
	_core = _console->GetCore();
	_cpuType = cpuType;
	_cpuMemoryType = DebugUtilities::GetCpuMemoryType(cpuType);
	_isRsp = cpuType == CpuType::N64Rsp;

	_disassembler = debugger->GetDisassembler();
	_settings = _emu->GetSettings();

	if(_isRsp) {
		_rspTraceLogger.reset(new N64RspTraceLogger(debugger, this, _console));
	} else {
		_traceLogger.reset(new N64TraceLogger(debugger, this, _console));
	}
	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, cpuType, nullptr));
	_step.reset(new StepRequest());
}

N64Debugger::~N64Debugger()
{
	if(!_isRsp) {
		//Nothing stays frozen when the debugger's windows are closed
		for(int i = 1; i < (int)N64MemoryId::Count; i++) {
			_core->SetFrozen((N64MemoryId)i, 0, UINT32_MAX, false);
		}
	}
}

void N64Debugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

void N64Debugger::ProcessInstruction()
{
	const N64Instruction& instruction = _console->GetInstruction(_cpuType);
	const uint32_t pc = instruction.Address;
	const uint32_t opCode = instruction.OpCode;

	AddressInfo addressInfo = N64Console::GetAbsoluteAddress(pc, _cpuType);
	MemoryOperationInfo operation(pc, opCode, MemoryOperationType::ExecOpCode, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();

	if(DebugUtilities::HasInstructions(addressInfo.Type)) {
		_disassembler->BuildCache(addressInfo, 0, _cpuType);
	}

	const uint32_t sp = GetStackPointer();
	ProcessCallStackUpdates(addressInfo, pc, sp);
	SetPreviousInstruction(pc, opCode);

	if(_step->BreakAddress == (int64_t)pc && _step->BreakStackPointer == (int64_t)sp && !_stepOverCall) {
		//Step over/step out: back from the function
		_step->Break(BreakSource::CpuStep);
	}

	_step->ProcessCpuExec();
	ProcessTimeSteps();
	_debugger->ProcessBreakConditions<4>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);

	if(!_core->IsStateLoaded() && GetTraceLogger()->IsEnabled()) {
		//(A state was loaded while the debugger was stopped: this instruction won't be run)
		LogInstruction(pc, operation, addressInfo);
	}

	_console->ProcessDebuggerChanges();
	uint8_t needs = NeedInstruction(pc, opCode, addressInfo) ? N64InstructionNeeds::SeeAgain : 0;
	//(Not always the same instruction as above: the user can change the program counter)
	if(NeedAllInstructions() || _callPending || _returnPending || IsCallStackInstruction(_prevOpCode, _cpuType)) {
		needs |= N64InstructionNeeds::SeeNext;
	}
	_console->SetInstructionNeeds(needs);
}

void N64Debugger::LogInstruction(uint32_t pc, MemoryOperationInfo& operation, AddressInfo& addressInfo)
{
	DisassemblyInfo disInfo = _disassembler->GetDisassemblyInfo(addressInfo, pc, 0, _cpuType);
	if(_isRsp) {
		N64RspState state = _console->GetRspState();
		_rspTraceLogger->Log(state, disInfo, operation, addressInfo);
	} else {
		N64CpuState state = _console->GetCpuState();
		_traceLogger->Log(state, disInfo, operation, addressInfo);
	}
}

void N64Debugger::LogAccess(MemoryOperationInfo& operation, AddressInfo& addressInfo)
{
	if(GetTraceLogger()->IsEnabled()) {
		if(_isRsp) {
			_rspTraceLogger->LogNonExec(operation, addressInfo);
		} else {
			_traceLogger->LogNonExec(operation, addressInfo);
		}
	}
}

bool N64Debugger::NeedAllInstructions()
{
	//(Frames: see ProcessEndOfFrame)
	return _step->HasRequest || (int)_step->BreakNeeded || _stepClock > 0 || GetTraceLogger()->IsEnabled() || _debugger->HasBreakRequest() || _debugger->GetScriptManager()->HasCpuMemoryCallbacks() || IsStepBack();
}

bool N64Debugger::NeedInstruction(uint32_t addr, uint32_t opCode, AddressInfo& addressInfo)
{
	if(IsCallStackInstruction(opCode, _cpuType)) {
		return true;
	}

	MemoryOperationInfo operation(addr, opCode, MemoryOperationType::ExecOpCode, _cpuMemoryType);
	for(Breakpoint& breakpoint : _breakpointManager->GetBreakpoints(MemoryOperationType::ExecOpCode)) {
		if(breakpoint.Matches<4>(operation, addressInfo)) {
			return true;
		}
	}
	return false;
}

//The engine is slower when it has to show each access
bool N64Debugger::NeedAccesses()
{
	return _breakpointManager->HasBreakpointForType(MemoryOperationType::Read) || _breakpointManager->HasBreakpointForType(MemoryOperationType::Write) || GetTraceLogger()->IsEnabled() || _debugger->GetScriptManager()->HasCpuMemoryCallbacks();
}

void N64Debugger::ProcessChanges()
{
	if(_breakpointVersion != _breakpointManager->GetVersion()) {
		_breakpointVersion = _breakpointManager->GetVersion();
		_core->ForgetInstructions();
		_console->UpdateHooks();
	}
	if(NeedAllInstructions()) {
		_core->NeedInstructions(_isRsp);
	}
}

template<uint8_t accessWidth>
void N64Debugger::ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = N64Console::GetAbsoluteAddress(addr, _cpuType);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();
	LogAccess(operation, addressInfo);

	_instructionRunning = true;
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	_instructionRunning = false;
	_console->ProcessDebuggerChanges();
}

template<uint8_t accessWidth>
void N64Debugger::ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = N64Console::GetAbsoluteAddress(addr, _cpuType);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();

	_instructionRunning = true;
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	_instructionRunning = false;
	_console->ProcessDebuggerChanges();

	LogAccess(operation, addressInfo);
}

void N64Debugger::PushCall(uint32_t source, AddressInfo& destAddr, uint32_t destPc, uint32_t returnStackPointer)
{
	const uint32_t returnAddress = GetReturnAddress(source);
	AddressInfo src = N64Console::GetAbsoluteAddress(source, _cpuType);
	AddressInfo ret = N64Console::GetAbsoluteAddress(returnAddress, _cpuType);
	_callstackManager->Push(src, source, destAddr, destPc, ret, returnAddress, returnStackPointer, StackFrameFlags::None);

	if(_stepOverCall) {
		_stepOverCall = false;
		_step->BreakStackPointer = returnStackPointer;
	}
}

void N64Debugger::ProcessCallStackUpdates(AddressInfo& destAddr, uint32_t destPc, uint32_t sp)
{
	if(_callPending) {
		_callPending = false;
		if(destPc != GetReturnAddress(_callSource)) {
			PushCall(_callSource, destAddr, destPc, sp);
		} else if(_stepOverCall) {
			//BLTZAL and BGEZAL don't always jump
			_stepOverCall = false;
			_step->BreakStackPointer = sp;
		}
	} else if(_returnPending) {
		_returnPending = false;
		_callstackManager->Pop(destAddr, destPc, sp);
	}

	if(N64DisUtils::IsJumpToSub(_prevOpCode, _cpuType)) {
		if(N64DisUtils::IsLikelyJumpToSub(_prevOpCode, _cpuType) && destPc == GetReturnAddress(_prevProgramCounter)) {
			//It didn't jump: these don't run the next instruction then
			if(_stepOverCall) {
				_stepOverCall = false;
				_step->BreakStackPointer = sp;
			}
		} else {
			_callPending = true;
			_callSource = _prevProgramCounter;
		}
	} else if(N64DisUtils::IsReturnInstruction(_prevOpCode)) {
		_returnPending = true;
	} else if(N64DisUtils::IsReturnFromException(_prevOpCode, _cpuType)) {
		//(There is no delay slot after this one)
		const bool isUnknown = _callstackManager->GetReturnAddress() == (int32_t)UnknownAddress;
		_callstackManager->Pop(destAddr, isUnknown ? UnknownAddress : destPc, sp);
		if(isUnknown && _callstackManager->GetLastTarget() == (int32_t)UnknownAddress) {
			//The handler has added the page of the function that was called before the exception
			_callstackManager->SetLastTarget(destAddr, destPc);
		}
	}
}

void N64Debugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
	const uint32_t sp = GetStackPointer();
	if(originalPc == _prevProgramCounter && N64DisUtils::IsSystemCall(_prevOpCode, _cpuType)) {
		//The game continues after this instruction
		originalPc += N64DisUtils::GetOpSize();
	} else if(originalPc != _prevProgramCounter && !(_prevIsDelaySlot && originalPc + N64DisUtils::GetOpSize() == _prevProgramCounter)) {
		//If a call/return occurred just before the interrupt, it needs to be processed now
		AddressInfo dest = N64Console::GetAbsoluteAddress(originalPc, _cpuType);
		ProcessCallStackUpdates(dest, originalPc, sp);
	}
	//(Same address, or the one of the previous jump: the instruction after a jump was interrupted. The jump will be run again.)
	ResetPrevOpCode();

	AddressInfo ret = N64Console::GetAbsoluteAddress(originalPc, _cpuType);
	AddressInfo dest = N64Console::GetAbsoluteAddress(currentPc, _cpuType);
	_callstackManager->Push(ret, originalPc, dest, currentPc, ret, originalPc, sp, StackFrameFlags::Irq);
	_step->ProcessNmiIrq(forNmi);
	_console->ProcessDebuggerChanges();
}

void N64Debugger::ProcessEndOfFrame(bool hasInstructionHooks)
{
	AllowChangeProgramCounter = true;
	InstructionProgress.CurrentCycle = 0;

	if(!IsStepBack()) {
		if(_stepFrameCount > 0) {
			_stepFrameCount--;
			if(_stepFrameCount == 0) {
				_step->Break(BreakSource::PpuStep);
			}
		}

		if(!hasInstructionHooks || (_isRsp && _core->IsRspHalted())) {
			//The end of the frame counts as an instruction when the debugger isn't called for the real ones, or when there are none
			_step->ProcessCpuExec();
		}

		if((int)_step->BreakNeeded) {
			_debugger->SleepUntilResume(_cpuType, _step->GetBreakSource());
		}
	}

	if(_debugger->HasBreakRequest()) {
		_debugger->SleepUntilResume(_cpuType, BreakSource::Unspecified);
	}

	AllowChangeProgramCounter = false;
	_console->ProcessDebuggerChanges();
}

void N64Debugger::Run()
{
	_step.reset(new StepRequest());
	_stepClock = 0;
	_stepFrameCount = 0;
	_stepOverCall = false;
}

void N64Debugger::Step(int32_t stepCount, StepType type)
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
			if(_callPending || N64DisUtils::IsJumpToSub(_prevOpCode, _cpuType)) {
				//(The debugger is stopped at the call, or at its delay slot)
				_stepOverCall = true;
				step.BreakAddress = GetReturnAddress(_callPending ? _callSource : _prevProgramCounter);
			} else if(N64DisUtils::IsSystemCall(_prevOpCode, _cpuType)) {
				step.BreakAddress = _prevProgramCounter + N64DisUtils::GetOpSize();
				step.BreakStackPointer = GetStackPointer();
			} else {
				step.StepCount = 1;
			}
			break;

		//These stop before the first instruction that is run after the given time
		case StepType::PpuStep: _stepClock = _core->GetClock() + std::max<uint64_t>(1, (uint64_t)stepCount); break;
		case StepType::PpuScanline: _stepClock = _core->GetClock() + (uint64_t)stepCount * ClocksPerLine; break;

		case StepType::SpecificScanline:
			step.BreakScanline = stepCount;
			if(_console->GetPpuState().Scanline == (uint32_t)stepCount) {
				//Already on this line: stop on the one of the next frame
				_stepClock = _core->GetClock() + ClocksPerLine * 3 / 2;
			}
			break;

		//Stops at the end of a frame, when the picture is complete
		case StepType::PpuFrame: _stepFrameCount = stepCount; break;
	}

	_step.reset(new StepRequest(step));
}

void N64Debugger::ProcessTimeSteps()
{
	if(_step->HasScanlineBreakRequest()) {
		if(InstructionProgress.StartCycle >= _stepClock && _console->GetPpuState().Scanline == (uint32_t)_step->BreakScanline) {
			_step->Break(BreakSource::PpuStep);
		}
	} else if(_stepClock > 0 && InstructionProgress.StartCycle >= _stepClock) {
		_stepClock = 0;
		_step->Break(BreakSource::PpuStep);
	}
}

StepBackConfig N64Debugger::GetStepBackConfig()
{
	//Each instruction of the main processor starts at another clock
	return {
		_instructionRunning ? _core->GetInstructionClock() : _core->GetClock(),
		ClocksPerLine,
		ClocksPerLine * (_core->IsPal() ? 313u : 263u),
		//The states are big (12.7 MB): only keep those of the last instructions
		64,
		8
	};
}

//The memory viewer adds the start of an unused part of the processor's memory to say which memory it shows
//(see GetFreezeAddressOffset in UI/Interop/MemoryTypeExtensions.cs). Other addresses are those of the processor.
bool N64Debugger::GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count)
{
	count = end - start + 1;
	offset = start & 0x00FFFFFF;
	switch(start >> 24) {
		case 0xD0: type = MemoryType::N64WorkRam; return true;
		case 0xD1: type = MemoryType::N64RspDmem; return true;
		case 0xD2: type = MemoryType::N64RspImem; return true;
		default: return false;
	}
}

void N64Debugger::UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
{
	//The emulation thread uses the lists that are changed here
	DebugBreakHelper helper(_debugger);

	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->SetFrozen(N64Console::GetMemoryId(type), offset, count, freeze);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = N64Console::GetAbsoluteAddress((uint32_t)addr, _cpuType);
		if(absAddr.Address >= 0) {
			_core->SetFrozen(N64Console::GetMemoryId(absAddr.Type), absAddr.Address, 1, freeze);
		}
	}
}

void N64Debugger::GetFrozenState(uint32_t start, uint32_t end, bool* outState)
{
	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->GetFrozen(N64Console::GetMemoryId(type), offset, count, outState);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = N64Console::GetAbsoluteAddress((uint32_t)addr, _cpuType);
		outState[addr - start] = false;
		if(absAddr.Address >= 0) {
			_core->GetFrozen(N64Console::GetMemoryId(absAddr.Type), absAddr.Address, 1, &outState[addr - start]);
		}
	}
}

DebuggerFeatures N64Debugger::GetSupportedFeatures()
{
	//Other threads (save states...) also use this to know if the console is stopped at a place where everything can be changed
	DebuggerFeatures features = {};
	features.RunToIrq = !_isRsp;
	features.StepOver = true;
	features.StepOut = true;
	features.StepBack = !_isRsp; //The console can only be saved between 2 instructions of the main processor
	features.CallStack = true;
	features.ChangeProgramCounter = AllowChangeProgramCounter;

	if(_isRsp) {
		features.CpuVectors[features.CpuVectorCount++] = { "Start", 0x1000, VectorType::Direct };
	} else {
		features.CpuVectors[features.CpuVectorCount++] = { "Start", DebugUtilities::N64RspPosition + 0x40, VectorType::Direct };
		const uint32_t entryPoint = DebugUtilities::GetN64Position(_core->GetRomInfo().EntryPoint);
		if(entryPoint < DebugUtilities::N64RspPosition) {
			features.CpuVectors[features.CpuVectorCount++] = { "Game", entryPoint, VectorType::Direct };
		}
		features.CpuVectors[features.CpuVectorCount++] = { "Exceptions", 0x180, VectorType::Direct };
		features.CpuVectors[features.CpuVectorCount++] = { "Virtual memory", 0, VectorType::Direct };
	}
	return features;
}

void N64Debugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
	if(!updateDebuggerOnly) {
		_console->SetProgramCounter(addr, _cpuType);
	}
	UpdatePreviousInstruction();
}

void N64Debugger::UpdatePreviousInstruction()
{
	//The debugger isn't called again for the instruction where it is stopped
	_console->UpdateInstruction(_cpuType);
	const N64Instruction& instruction = _console->GetInstruction(_cpuType);
	_callPending = false;
	_returnPending = false;
	_prevOpCode = 0;
	SetPreviousInstruction(instruction.Address, instruction.OpCode);
}

void N64Debugger::SetPreviousInstruction(uint32_t addr, uint32_t opCode)
{
	_prevIsDelaySlot = N64DisUtils::IsJump(_prevOpCode, _cpuType);
	_prevProgramCounter = addr;
	_prevOpCode = opCode;
}

void N64Debugger::ResetPrevOpCode()
{
	//The current instruction isn't the result of a jump
	_prevOpCode = 0;
	_prevIsDelaySlot = false;
	_callPending = false;
	_returnPending = false;
}

uint32_t N64Debugger::GetProgramCounter(bool getInstPc)
{
	if(_isRsp) {
		return getInstPc && _instructionRunning ? _console->GetInstruction(_cpuType).Address : _core->GetRspProgramCounter();
	}
	return DebugUtilities::GetN64PhysicalPosition(getInstPc && _instructionRunning ? _core->GetInstructionAddress() : _core->GetProgramCounter());
}

uint32_t N64Debugger::GetRegister(int reg)
{
	return _isRsp ? _core->GetRspRegister(reg) : (uint32_t)_core->GetRegister(reg);
}

//The RSP's programs use all the registers as they like
uint32_t N64Debugger::GetStackPointer()
{
	return _isRsp ? 0 : GetRegister(29);
}

uint64_t N64Debugger::GetCpuCycleCount(bool forProfiler)
{
	return _core->GetClock();
}

BaseEventManager* N64Debugger::GetEventManager()
{
	return nullptr;
}

IAssembler* N64Debugger::GetAssembler()
{
	return nullptr;
}

CallstackManager* N64Debugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* N64Debugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* N64Debugger::GetTraceLogger()
{
	return _isRsp ? (ITraceLogger*)_rspTraceLogger.get() : (ITraceLogger*)_traceLogger.get();
}

BaseState& N64Debugger::GetState()
{
	if(_isRsp) {
		_rspState = _console->GetRspState();
		return _rspState;
	}
	_state = _console->GetCpuState();
	return _state;
}

void N64Debugger::SetCpuState(BaseState& state)
{
	if(_isRsp) {
		_console->SetRspState((N64RspState&)state);
	} else {
		_console->SetCpuState((N64CpuState&)state);
	}
	UpdatePreviousInstruction();
}

void N64Debugger::GetPpuState(BaseState& state)
{
	(N64PpuState&)state = _console->GetPpuState();
}

void N64Debugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		shared_ptr<N64Controller> controller = std::dynamic_pointer_cast<N64Controller>(controlManager->GetControlDeviceByIndex(i));
		if(controller && inputOverrides[i].HasPressedButton()) {
			controller->SetBitValue(N64Controller::Buttons::A, inputOverrides[i].A);
			controller->SetBitValue(N64Controller::Buttons::B, inputOverrides[i].B);
			controller->SetBitValue(N64Controller::Buttons::Z, inputOverrides[i].Select);
			controller->SetBitValue(N64Controller::Buttons::L, inputOverrides[i].L);
			controller->SetBitValue(N64Controller::Buttons::R, inputOverrides[i].R);
			controller->SetBitValue(N64Controller::Buttons::Start, inputOverrides[i].Start);
			controller->SetBitValue(N64Controller::Buttons::Up, inputOverrides[i].Up);
			controller->SetBitValue(N64Controller::Buttons::Down, inputOverrides[i].Down);
			controller->SetBitValue(N64Controller::Buttons::Left, inputOverrides[i].Left);
			controller->SetBitValue(N64Controller::Buttons::Right, inputOverrides[i].Right);
		}
	}
	controlManager->RefreshHubState();
}

template void N64Debugger::ProcessRead<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void N64Debugger::ProcessRead<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void N64Debugger::ProcessRead<4>(uint32_t addr, uint32_t value, MemoryOperationType type);

template void N64Debugger::ProcessWrite<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void N64Debugger::ProcessWrite<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void N64Debugger::ProcessWrite<4>(uint32_t addr, uint32_t value, MemoryOperationType type);
