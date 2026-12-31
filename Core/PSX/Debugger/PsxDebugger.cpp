#include "pch.h"
#include "PSX/Debugger/PsxDebugger.h"
#include "PSX/Debugger/PsxDisUtils.h"
#include "PSX/Debugger/PsxTraceLogger.h"
#include "PSX/PsxConsole.h"
#include "PSX/Input/PsxController.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/MemoryAccessCounter.h"
#include "Debugger/ScriptManager.h"
#include "Shared/BaseControlManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"

//The call stack changes after these instructions
static bool IsCallStackInstruction(uint32_t opCode)
{
	return PsxDisUtils::IsJumpToSub(opCode) || PsxDisUtils::IsReturnInstruction(opCode) || PsxDisUtils::IsReturnFromException(opCode) || PsxDisUtils::IsSystemCall(opCode);
}

PsxDebugger::PsxDebugger(Debugger* debugger) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (PsxConsole*)debugger->GetConsole();
	_core = _console->GetCore();

	_disassembler = debugger->GetDisassembler();
	_memoryAccessCounter = debugger->GetMemoryAccessCounter();
	_settings = _emu->GetSettings();

	_traceLogger.reset(new PsxTraceLogger(debugger, this, _console));
	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, CpuType::Psx, nullptr));
	_step.reset(new StepRequest());
}

PsxDebugger::~PsxDebugger()
{
	//Nothing stays frozen when the debugger's windows are closed
	for(int i = 1; i < (int)PsxMemoryId::Count; i++) {
		_core->SetFrozen((PsxMemoryId)i, 0, UINT32_MAX, false);
	}
}

void PsxDebugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

void PsxDebugger::ProcessInstruction()
{
	const PsxInstruction& instruction = _console->GetInstruction();
	uint32_t pc = instruction.Address;
	uint32_t opCode = instruction.OpCode;

	AddressInfo addressInfo = _console->GetAbsoluteAddress(pc);
	MemoryOperationInfo operation(pc, opCode, MemoryOperationType::ExecOpCode, MemoryType::PsxMemory);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();

	if(addressInfo.Address >= 0) {
		_memoryAccessCounter->ProcessMemoryExec<4>(addressInfo, InstructionProgress.StartCycle);
		_disassembler->BuildCache(addressInfo, 0, CpuType::Psx);
	}

	uint32_t sp = GetRegister(29);
	ProcessCallStackUpdates(addressInfo, pc, sp);
	SetPreviousInstruction(pc, opCode);

	if(_step->BreakAddress == (int64_t)pc && _step->BreakStackPointer == (int64_t)sp && !_stepOverCall) {
		//Step over/step out: back from the function
		_step->Break(BreakSource::CpuStep);
	}

	_step->ProcessCpuExec();
	ProcessTimeSteps();
	_debugger->ProcessBreakConditions<4>(CpuType::Psx, *_step.get(), _breakpointManager.get(), operation, addressInfo);

	if(!_core->IsFrameAborted() && _traceLogger->IsEnabled()) {
		//(A state was loaded while the debugger was stopped: this instruction won't be run)
		DisassemblyInfo disInfo = _disassembler->GetDisassemblyInfo(addressInfo, pc, 0, CpuType::Psx);
		PsxCpuState state = _console->GetCpuState(false);
		_traceLogger->Log(state, disInfo, operation, addressInfo);
	}

	ProcessChanges();
	uint8_t needs = NeedInstruction(pc, opCode, addressInfo) ? PsxInstructionNeeds::SeeAgain : 0;
	//(Not always the same instruction as above: the user can change the program counter)
	if(NeedAllInstructions() || _callPending || _returnPending || IsCallStackInstruction(_prevOpCode)) {
		needs |= PsxInstructionNeeds::SeeNext;
	}
	_console->SetInstructionNeeds(needs);
}

void PsxDebugger::ProcessInstructionCount(uint32_t addr, uint32_t count)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr);
	if(addressInfo.Address >= 0) {
		_memoryAccessCounter->ProcessMemoryExec<4>(addressInfo, _core->GetClock(), count);
	}
}

bool PsxDebugger::NeedAllInstructions()
{
	//(Frames: see ProcessEndOfFrame)
	return _step->HasRequest || (int)_step->BreakNeeded || _stepClock > 0 || _traceLogger->IsEnabled() || _debugger->HasBreakRequest() || _debugger->GetScriptManager()->HasCpuMemoryCallbacks() || IsStepBack();
}

bool PsxDebugger::NeedInstruction(uint32_t addr, uint32_t opCode, AddressInfo& addressInfo)
{
	if(IsCallStackInstruction(opCode)) {
		return true;
	}

	MemoryOperationInfo operation(addr, opCode, MemoryOperationType::ExecOpCode, MemoryType::PsxMemory);
	for(Breakpoint& breakpoint : _breakpointManager->GetBreakpoints(MemoryOperationType::ExecOpCode)) {
		if(breakpoint.Matches<4>(operation, addressInfo)) {
			return true;
		}
	}
	return false;
}

//The debugger can have been stopped before this: the user may have added a breakpoint, or started a step
void PsxDebugger::ProcessChanges()
{
	if(_breakpointVersion != _breakpointManager->GetVersion()) {
		_breakpointVersion = _breakpointManager->GetVersion();
		_core->ForgetInstructions();
	}
	if(NeedAllInstructions()) {
		_core->NeedInstructions();
	}
}

template<uint8_t accessWidth>
void PsxDebugger::ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr);
	MemoryOperationInfo operation(addr, value, type, MemoryType::PsxMemory);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();

	if(addressInfo.Address >= 0) {
		_memoryAccessCounter->ProcessMemoryRead<accessWidth>(addressInfo, InstructionProgress.StartCycle);
	}

	if(_traceLogger->IsEnabled()) {
		_traceLogger->LogNonExec(operation, addressInfo);
	}

	_instructionRunning = true;
	_debugger->ProcessBreakConditions<accessWidth>(CpuType::Psx, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	_instructionRunning = false;
	ProcessChanges();
}

template<uint8_t accessWidth>
void PsxDebugger::ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr);
	MemoryOperationInfo operation(addr, value, type, MemoryType::PsxMemory);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();

	_instructionRunning = true;
	_debugger->ProcessBreakConditions<accessWidth>(CpuType::Psx, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	_instructionRunning = false;
	ProcessChanges();

	if(addressInfo.Address >= 0) {
		_disassembler->InvalidateCache(addressInfo, CpuType::Psx);
		_memoryAccessCounter->ProcessMemoryWrite<accessWidth>(addressInfo, InstructionProgress.StartCycle);
	}

	if(_traceLogger->IsEnabled()) {
		_traceLogger->LogNonExec(operation, addressInfo);
	}
}

//Address where a function returns: the 2 instructions of the call were run
static uint32_t GetReturnAddress(uint32_t source)
{
	return source + PsxDisUtils::GetOpSize() * 2;
}

void PsxDebugger::PushCall(uint32_t source, AddressInfo& destAddr, uint32_t destPc, uint32_t returnStackPointer)
{
	uint32_t returnAddress = GetReturnAddress(source);
	AddressInfo src = _console->GetAbsoluteAddress(source);
	AddressInfo ret = _console->GetAbsoluteAddress(returnAddress);
	_callstackManager->Push(src, source, destAddr, destPc, ret, returnAddress, returnStackPointer, StackFrameFlags::None);

	if(_stepOverCall) {
		_stepOverCall = false;
		_step->BreakStackPointer = returnStackPointer;
	}
}

void PsxDebugger::ProcessCallStackUpdates(AddressInfo& destAddr, uint32_t destPc, uint32_t sp)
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

	if(PsxDisUtils::IsJumpToSub(_prevOpCode)) {
		_callPending = true;
		_callSource = _prevProgramCounter;
	} else if(PsxDisUtils::IsReturnInstruction(_prevOpCode)) {
		_returnPending = true;
	} else if(PsxDisUtils::IsReturnFromException(_prevOpCode)) {
		//It's already in the delay slot of a jump
		_callstackManager->Pop(destAddr, destPc, sp);
	}
}

void PsxDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
	uint32_t sp = GetRegister(29);
	if(originalPc == _prevProgramCounter && PsxDisUtils::IsSystemCall(_prevOpCode)) {
		//The BIOS continues after this instruction
		originalPc += PsxDisUtils::GetOpSize();
	} else if(originalPc != _prevProgramCounter) {
		//If a call/return occurred just before the interrupt, it needs to be processed now
		AddressInfo dest = _console->GetAbsoluteAddress(originalPc);
		ProcessCallStackUpdates(dest, originalPc, sp);
	}
	//(Same address: the instruction after a jump was interrupted. The jump will be run again.)
	ResetPrevOpCode();

	AddressInfo ret = _console->GetAbsoluteAddress(originalPc);
	AddressInfo dest = _console->GetAbsoluteAddress(currentPc);
	_callstackManager->Push(ret, originalPc, dest, currentPc, ret, originalPc, sp, StackFrameFlags::Irq);
	_step->ProcessNmiIrq(forNmi);
	ProcessChanges();
}

void PsxDebugger::ProcessEndOfFrame(bool hasInstructionHooks)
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

		if(!hasInstructionHooks) {
			//The end of the frame counts as an instruction when the debugger isn't called for the real ones
			_step->ProcessCpuExec();
		}

		if((int)_step->BreakNeeded) {
			_debugger->SleepUntilResume(CpuType::Psx, _step->GetBreakSource());
		}
	}

	if(_debugger->HasBreakRequest()) {
		_debugger->SleepUntilResume(CpuType::Psx, BreakSource::Unspecified);
	}

	AllowChangeProgramCounter = false;
}

void PsxDebugger::Run()
{
	_step.reset(new StepRequest());
	_stepClock = 0;
	_stepFrameCount = 0;
	_stepOverCall = false;
}

void PsxDebugger::Step(int32_t stepCount, StepType type)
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
			if(_callPending || PsxDisUtils::IsJumpToSub(_prevOpCode)) {
				//(The debugger is stopped at the call, or at its delay slot)
				_stepOverCall = true;
				step.BreakAddress = GetReturnAddress(_callPending ? _callSource : _prevProgramCounter);
			} else if(PsxDisUtils::IsSystemCall(_prevOpCode)) {
				step.BreakAddress = _prevProgramCounter + PsxDisUtils::GetOpSize();
				step.BreakStackPointer = GetRegister(29);
			} else {
				step.StepCount = 1;
			}
			break;

		//These stop before the first instruction that is run after the given time
		case StepType::PpuStep: _stepClock = _core->GetClock() + std::max<uint64_t>(1, (uint64_t)stepCount * 7 / 11); break; //Clocks of the graphics chip
		case StepType::PpuScanline: _stepClock = _core->GetClock() + (uint64_t)stepCount * PsxCore::ClocksPerLine; break;

		case StepType::SpecificScanline:
			step.BreakScanline = stepCount;
			if(_console->GetPpuState().Scanline == (uint32_t)stepCount) {
				//Already on this line: stop on the one of the next frame
				_stepClock = _core->GetClock() + PsxCore::ClocksPerLine * 3 / 2;
			}
			break;

		//Stops at the end of a frame, when the picture is complete
		case StepType::PpuFrame: _stepFrameCount = stepCount; break;
	}

	_step.reset(new StepRequest(step));
}

void PsxDebugger::ProcessTimeSteps()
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

StepBackConfig PsxDebugger::GetStepBackConfig()
{
	//Several instructions can run at the same clock
	constexpr uint32_t instructionsPerClock = 256;
	return {
		_core->GetClock() * instructionsPerClock + _core->GetInstructionIndex(),
		PsxCore::ClocksPerLine * instructionsPerClock,
		PsxCore::ClocksPerLine * instructionsPerClock * (_core->IsPal() ? 314u : 263u),
		//The states are big (3.7 MB): only keep those of the last instructions
		64 * instructionsPerClock,
		8
	};
}

//The memory viewer adds the start of an unused part of the processor's memory to say which memory it shows
//(see GetFreezeAddressOffset in UI/Interop/MemoryTypeExtensions.cs). Other addresses are those of the processor.
bool PsxDebugger::GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count)
{
	count = end - start + 1;
	offset = start & 0x00FFFFFF;
	switch(start >> 24) {
		case 0xD0: type = MemoryType::PsxWorkRam; return true;
		case 0xD1: type = MemoryType::PsxScratchpad; return true;
		case 0xD2: type = MemoryType::PsxVideoRam; return true;
		case 0xD3: type = MemoryType::PsxSoundRam; return true;
		case 0xD4: type = MemoryType::PsxMemoryCard1; return true;
		case 0xD5: type = MemoryType::PsxMemoryCard2; return true;
		default: return false;
	}
}

void PsxDebugger::UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
{
	//The emulation thread uses the lists that are changed here
	DebugBreakHelper helper(_debugger);

	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->SetFrozen(PsxConsole::GetMemoryId(type), offset, count, freeze);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr);
		if(absAddr.Address >= 0) {
			_core->SetFrozen(PsxConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, freeze);
		}
	}
}

void PsxDebugger::GetFrozenState(uint32_t start, uint32_t end, bool* outState)
{
	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->GetFrozen(PsxConsole::GetMemoryId(type), offset, count, outState);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr);
		outState[addr - start] = false;
		if(absAddr.Address >= 0) {
			_core->GetFrozen(PsxConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, &outState[addr - start]);
		}
	}
}

DebuggerFeatures PsxDebugger::GetSupportedFeatures()
{
	//Other threads (save states...) also use this to know if the console is stopped at a place where everything can be changed
	DebuggerFeatures features = {};
	features.RunToIrq = true;
	features.StepOver = true;
	features.StepOut = true;
	features.StepBack = true;
	features.CallStack = true;
	features.ChangeProgramCounter = AllowChangeProgramCounter;

	features.CpuVectors[features.CpuVectorCount++] = { "BIOS", DebugUtilities::PsxBiosPosition, VectorType::Direct };
	features.CpuVectors[features.CpuVectorCount++] = { "Exceptions", 0x80, VectorType::Direct };
	uint32_t entryPoint = DebugUtilities::GetPsxPosition(_core->GetDiscInfo().EntryPoint);
	if(entryPoint > 0 && entryPoint < DebugUtilities::PsxHardwarePosition) {
		features.CpuVectors[features.CpuVectorCount++] = { "Game", entryPoint, VectorType::Direct };
	}
	return features;
}

void PsxDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
	if(!updateDebuggerOnly) {
		_core->SetProgramCounter(DebugUtilities::GetPsxAddress(addr));
	}
	UpdatePreviousInstruction();
}

void PsxDebugger::UpdatePreviousInstruction()
{
	//The debugger isn't called again for the instruction where it is stopped
	_console->UpdateInstruction();
	const PsxInstruction& instruction = _console->GetInstruction();
	_callPending = false;
	_returnPending = false;
	SetPreviousInstruction(instruction.Address, instruction.OpCode);
}

void PsxDebugger::SetPreviousInstruction(uint32_t addr, uint32_t opCode)
{
	_prevProgramCounter = addr;
	_prevOpCode = opCode;
}

void PsxDebugger::ResetPrevOpCode()
{
	//The current instruction isn't the result of a jump
	_prevOpCode = 0;
	_callPending = false;
	_returnPending = false;
}

uint32_t PsxDebugger::GetProgramCounter(bool getInstPc)
{
	if(getInstPc && _instructionRunning) {
		return DebugUtilities::GetPsxPosition(_core->GetInstructionAddress());
	}
	return DebugUtilities::GetPsxPosition(_core->GetProgramCounter());
}

uint32_t PsxDebugger::GetRegister(int reg)
{
	return _core->GetRegister(reg);
}

uint64_t PsxDebugger::GetCpuCycleCount(bool forProfiler)
{
	return _core->GetClock();
}

BaseEventManager* PsxDebugger::GetEventManager()
{
	return nullptr;
}

IAssembler* PsxDebugger::GetAssembler()
{
	return nullptr;
}

CallstackManager* PsxDebugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* PsxDebugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* PsxDebugger::GetTraceLogger()
{
	return _traceLogger.get();
}

BaseState& PsxDebugger::GetState()
{
	_state = _console->GetCpuState(true);
	return _state;
}

void PsxDebugger::SetCpuState(PsxCpuState& state)
{
	_console->SetCpuState(state);
	UpdatePreviousInstruction();
}

void PsxDebugger::GetPpuState(BaseState& state)
{
	(PsxPpuState&)state = _console->GetPpuState();
}

void PsxDebugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	for(int i = 0; i < PsxInput::DeviceCount; i++) {
		shared_ptr<PsxController> controller = std::dynamic_pointer_cast<PsxController>(controlManager->GetControlDeviceByIndex(i));
		if(controller && inputOverrides[i].HasPressedButton()) {
			controller->SetBitValue(PsxController::Buttons::Cross, inputOverrides[i].A);
			controller->SetBitValue(PsxController::Buttons::Circle, inputOverrides[i].B);
			controller->SetBitValue(PsxController::Buttons::Square, inputOverrides[i].X);
			controller->SetBitValue(PsxController::Buttons::Triangle, inputOverrides[i].Y);
			controller->SetBitValue(PsxController::Buttons::L1, inputOverrides[i].L);
			controller->SetBitValue(PsxController::Buttons::R1, inputOverrides[i].R);
			controller->SetBitValue(PsxController::Buttons::L2, inputOverrides[i].U);
			controller->SetBitValue(PsxController::Buttons::R2, inputOverrides[i].D);
			controller->SetBitValue(PsxController::Buttons::Select, inputOverrides[i].Select);
			controller->SetBitValue(PsxController::Buttons::Start, inputOverrides[i].Start);
			controller->SetBitValue(PsxController::Buttons::Up, inputOverrides[i].Up);
			controller->SetBitValue(PsxController::Buttons::Down, inputOverrides[i].Down);
			controller->SetBitValue(PsxController::Buttons::Left, inputOverrides[i].Left);
			controller->SetBitValue(PsxController::Buttons::Right, inputOverrides[i].Right);
		}
	}
	controlManager->RefreshHubState();
}

template void PsxDebugger::ProcessRead<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void PsxDebugger::ProcessRead<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void PsxDebugger::ProcessRead<4>(uint32_t addr, uint32_t value, MemoryOperationType type);

template void PsxDebugger::ProcessWrite<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void PsxDebugger::ProcessWrite<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void PsxDebugger::ProcessWrite<4>(uint32_t addr, uint32_t value, MemoryOperationType type);
