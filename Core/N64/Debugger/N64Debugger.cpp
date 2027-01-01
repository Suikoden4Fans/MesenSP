#include "pch.h"
#include "N64/Debugger/N64Debugger.h"
#include "N64/N64Console.h"
#include "N64/Input/N64Controller.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/MemoryAccessCounter.h"
#include "Shared/BaseControlManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"

N64Debugger::N64Debugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (N64Console*)debugger->GetConsole();
	_core = _console->GetCore();
	_cpuType = cpuType;

	_disassembler = debugger->GetDisassembler();
	_memoryAccessCounter = debugger->GetMemoryAccessCounter();
	_settings = _emu->GetSettings();

	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, cpuType, nullptr));
	_step.reset(new StepRequest());
}

N64Debugger::~N64Debugger()
{
	if(_cpuType == CpuType::N64) {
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

void N64Debugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
}

void N64Debugger::ProcessEndOfFrame()
{
	AllowChangeProgramCounter = true;
	InstructionProgress.CurrentCycle = 0;

	if(_stepFrameCount > 0) {
		_stepFrameCount--;
		if(_stepFrameCount == 0) {
			_step->Break(BreakSource::PpuStep);
		}
	}

	//The end of the frame counts as an instruction
	_step->ProcessCpuExec();

	if((int)_step->BreakNeeded) {
		_debugger->SleepUntilResume(_cpuType, _step->GetBreakSource());
	}
	if(_debugger->HasBreakRequest()) {
		_debugger->SleepUntilResume(_cpuType, BreakSource::Unspecified);
	}

	AllowChangeProgramCounter = false;
}

void N64Debugger::Run()
{
	_step.reset(new StepRequest());
	_stepFrameCount = 0;
}

void N64Debugger::Step(int32_t stepCount, StepType type)
{
	StepRequest step(type);
	_stepFrameCount = 0;
	if(type == StepType::PpuFrame) {
		//Stops at the end of a frame, when the picture is complete
		_stepFrameCount = stepCount;
	} else {
		step.StepCount = stepCount;
	}
	_step.reset(new StepRequest(step));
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
	features.ChangeProgramCounter = AllowChangeProgramCounter;
	return features;
}

void N64Debugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
}

uint32_t N64Debugger::GetProgramCounter(bool getInstPc)
{
	return 0;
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
	return nullptr;
}

BaseState& N64Debugger::GetState()
{
	if(_cpuType == CpuType::N64Rsp) {
		return _rspState;
	}
	return _state;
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
