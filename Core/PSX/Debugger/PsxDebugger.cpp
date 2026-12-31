#include "pch.h"
#include "PSX/Debugger/PsxDebugger.h"
#include "PSX/PsxConsole.h"
#include "PSX/Input/PsxController.h"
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

PsxDebugger::PsxDebugger(Debugger* debugger) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (PsxConsole*)debugger->GetConsole();
	_core = _console->GetCore();

	_disassembler = debugger->GetDisassembler();
	_memoryAccessCounter = debugger->GetMemoryAccessCounter();
	_settings = _emu->GetSettings();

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

void PsxDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
}

void PsxDebugger::ProcessEndOfFrame()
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
		_debugger->SleepUntilResume(CpuType::Psx, _step->GetBreakSource());
	}
	if(_debugger->HasBreakRequest()) {
		_debugger->SleepUntilResume(CpuType::Psx, BreakSource::Unspecified);
	}

	AllowChangeProgramCounter = false;
}

void PsxDebugger::Run()
{
	_step.reset(new StepRequest());
	_stepFrameCount = 0;
}

void PsxDebugger::Step(int32_t stepCount, StepType type)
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
	features.ChangeProgramCounter = AllowChangeProgramCounter;
	return features;
}

void PsxDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
}

uint32_t PsxDebugger::GetProgramCounter(bool getInstPc)
{
	return 0;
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
	return nullptr;
}

BaseState& PsxDebugger::GetState()
{
	return _state;
}

void PsxDebugger::GetPpuState(BaseState& state)
{
	(PsxPpuState&)state = _console->GetState().Ppu;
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
