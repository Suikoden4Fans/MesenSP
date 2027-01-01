#include "pch.h"
#include "Arcade/Debugger/ArcadeDebugger.h"
#include "Arcade/Debugger/ArcadeTraceLogger.h"
#include "Arcade/Input/ArcadeController.h"
#include "Arcade/ArcadeBoard.h"
#include "Arcade/ArcadeConsole.h"
#include "Arcade/ArcadeControlManager.h"
#include "Arcade/ArcadeM68k.h"
#include "Arcade/ArcadeZ80.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/CdlManager.h"
#include "Debugger/CodeDataLogger.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/MemoryAccessCounter.h"
#include "Debugger/MemoryDumper.h"
#include "Debugger/StepBackManager.h"
#include "MD/Debugger/MdDisUtils.h"
#include "SMS/Debugger/SmsDisUtils.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"
#include "Utilities/HexUtilities.h"

ArcadeDebugger::ArcadeDebugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_settings = _emu->GetSettings();
	_disassembler = debugger->GetDisassembler();
	_memoryAccessCounter = debugger->GetMemoryAccessCounter();

	_console = (ArcadeConsole*)debugger->GetConsole();
	_board = _console->GetBoard();
	_cpu = _console->GetCpu();
	_soundCpu = _console->GetSoundCpu();

	_cpuType = cpuType;
	_isM68k = cpuType == CpuType::ArcadeM68k;
	_cpuMemoryType = _isM68k ? MemoryType::ArcadeMemory : MemoryType::ArcadeZ80Memory;
	_romType = _isM68k ? MemoryType::ArcadePrgRom : MemoryType::ArcadeZ80Rom;

	_codeDataLogger.reset(new CodeDataLogger(debugger, _romType, _emu->GetMemory(_romType).Size, cpuType, 0));
	if(_isM68k) {
		_cdlFile = _codeDataLogger->GetCdlFilePath(_emu->GetRomInfo().RomFile.GetFileName());
		_codeDataLogger->LoadCdlFile(_cdlFile, _settings->GetDebugConfig().AutoResetCdl);
		_m68kTraceLogger.reset(new ArcadeM68kTraceLogger(debugger, this, _console));
		_traceLogger = _m68kTraceLogger.get();
	} else {
		_z80TraceLogger.reset(new ArcadeZ80TraceLogger(debugger, this, _console));
		_traceLogger = _z80TraceLogger.get();
	}

	_stepBackManager.reset(new StepBackManager(_emu, this));
	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, cpuType, nullptr));
	_step.reset(new StepRequest());
}

ArcadeDebugger::~ArcadeDebugger()
{
	if(!_cdlFile.empty()) {
		_codeDataLogger->SaveCdlFile(_cdlFile);
	}
}

void ArcadeDebugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

AddressInfo ArcadeDebugger::GetAbsoluteAddress(uint32_t addr)
{
	return _isM68k ? _board->GetAbsoluteAddress(addr) : _board->GetSoundAbsoluteAddress((uint16_t)addr);
}

uint32_t ArcadeDebugger::GetCurrentPc()
{
	return _isM68k ? (_cpu->GetInstructionPc() & 0xFFFFFF) : _soundCpu->GetState().PC;
}

uint32_t ArcadeDebugger::GetStackPointer()
{
	if(_isM68k) {
		M68kRegisters regs = _cpu->GetRegisters();
		return (regs.Sr & 0x2000) ? regs.Ssp : regs.Usp;
	}
	return _soundCpu->GetState().SP;
}

uint16_t ArcadeDebugger::ReadOpCode(uint32_t pc)
{
	if(_isM68k) {
		return _board->Peek(pc & 0xFFFFFE);
	}
	uint8_t opCode = _board->SoundPeekOpCode((uint16_t)pc);
	return opCode == 0xED ? (0xED | (_board->SoundPeekOpCode((uint16_t)(pc + 1)) << 8)) : opCode;
}

uint8_t ArcadeDebugger::GetOpSize(uint16_t opCode, uint32_t pc)
{
	if(_isM68k) {
		return MdDisUtils::GetOpSize(pc, _cpuMemoryType, _debugger->GetMemoryDumper());
	}
	return SmsDisUtils::GetOpSize((uint8_t)opCode, pc, _cpuMemoryType, _debugger->GetMemoryDumper());
}

bool ArcadeDebugger::IsJumpToSub(uint16_t opCode)
{
	return _isM68k ? MdDisUtils::IsJumpToSub(opCode) : SmsDisUtils::IsJumpToSub((uint8_t)opCode);
}

bool ArcadeDebugger::IsReturn(uint16_t opCode)
{
	return _isM68k ? MdDisUtils::IsReturnInstruction(opCode) : SmsDisUtils::IsReturnInstruction(opCode);
}

void ArcadeDebugger::ProcessInstruction()
{
	uint32_t pc = GetCurrentPc();
	AddressInfo addressInfo = GetAbsoluteAddress(pc);
	uint16_t opCode = ReadOpCode(pc);
	uint8_t opSize = GetOpSize(opCode, pc);
	MemoryOperationInfo operation(pc, opCode & (_isM68k ? 0xFFFF : 0xFF), MemoryOperationType::ExecOpCode, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;

	uint64_t startCycle = GetCpuCycleCount(false);
	if(startCycle < InstructionProgress.StartCycle) {
		//An earlier state was loaded (rewind, step back of the other processor): the last instruction isn't the one before this one
		ResetPrevOpCode();
	}
	InstructionProgress.StartCycle = startCycle;

	if(addressInfo.Address >= 0) {
		if(addressInfo.Type == _romType) {
			CdlFlags::CdlFlags flags = _isM68k ? MdDisUtils::GetOpFlags(_prevOpCode, pc, _prevProgramCounter, _prevOpSize) : SmsDisUtils::GetOpFlags((uint8_t)_prevOpCode, (uint16_t)pc, (uint16_t)_prevProgramCounter);
			_codeDataLogger->SetCode(addressInfo.Address, flags);
			for(int i = 1; i < opSize; i++) {
				_codeDataLogger->SetCode(addressInfo.Address + i);
			}
		}
		_disassembler->BuildCache(addressInfo, 0, _cpuType);
	}

	ProcessCallStackUpdates(addressInfo, pc, GetStackPointer());

	if(_traceLogger->IsEnabled()) {
		DisassemblyInfo disInfo = _disassembler->GetDisassemblyInfo(addressInfo, pc, 0, _cpuType);
		if(_isM68k) {
			_m68kState = _cpu->GetState();
			_m68kTraceLogger->Log(_m68kState, disInfo, operation, addressInfo);
		} else {
			_z80TraceLogger->Log(_soundCpu->GetState(), disInfo, operation, addressInfo);
		}
	}
	_memoryAccessCounter->ProcessMemoryExec(addressInfo, _console->GetMasterClock());
	if(_isM68k) {
		//(The other words: see ProcessRead)
		for(int i = 2; i < opSize; i += 2) {
			AddressInfo operand = GetAbsoluteAddress(pc + i);
			_memoryAccessCounter->ProcessMemoryExec(operand, _console->GetMasterClock());
		}
	}

	_prevOpCode = opCode;
	_prevProgramCounter = pc;
	_prevStackPointer = GetStackPointer();
	_prevOpSize = opSize;

	_step->ProcessCpuExec();
	ProcessTimeSteps();
	if(_isM68k) {
		//The processor has already read the next 2 words: it has to read them again if the user has changed the program while it was stopped
		uint16_t nextWord = _board->Peek(pc + 2);
		_debugger->ProcessBreakConditions(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
		if(pc == GetCurrentPc() && (opCode != ReadOpCode(pc) || nextWord != _board->Peek(pc + 2))) {
			_cpu->ReloadPrefetch();
		}
	} else {
		_debugger->ProcessBreakConditions(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
	}
}

template<uint8_t accessWidth>
void ArcadeDebugger::ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = GetAbsoluteAddress(addr);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);

	if(_isM68k && type == MemoryOperationType::ExecOperand) {
		//The 68000 reads 2 words of the program in advance, also after a jump: ProcessInstruction knows what is really run
		_step->ProcessCpuCycle();
		if((int)GetAccessStep().BreakNeeded) {
			InstructionProgress.LastMemOperation = operation;
			_debugger->ProcessBreakConditions<accessWidth>(_cpuType, GetAccessStep(), _breakpointManager.get(), operation, addressInfo);
		}
		return;
	}
	InstructionProgress.LastMemOperation = operation;

	if(addressInfo.Address >= 0 && addressInfo.Type == _romType && type != MemoryOperationType::ExecOperand) {
		_codeDataLogger->SetData<0, accessWidth>(addressInfo.Address);
	}

	if(_traceLogger->IsEnabled()) {
		if(_isM68k) {
			_m68kTraceLogger->LogNonExec(operation, addressInfo);
		} else {
			_z80TraceLogger->LogNonExec(operation, addressInfo);
		}
	}

	if(type == MemoryOperationType::ExecOperand) {
		_memoryAccessCounter->ProcessMemoryExec(addressInfo, _console->GetMasterClock());
	} else {
		ReadResult result = _memoryAccessCounter->ProcessMemoryRead<accessWidth>(addressInfo, _console->GetMasterClock());
		if(((int)result & (int)ReadResult::FirstUninitRead) && !(_isM68k && (_prevOpCode & 0xFF00) == 0x4200)) { //(CLR reads the memory before it clears it)
			_debugger->Log(string(_isM68k ? "[68K]" : "[Z80]") + " Uninitialized memory read: $" + HexUtilities::ToHex24(addr));
		}
	}
	_step->ProcessCpuCycle();
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, GetAccessStep(), _breakpointManager.get(), operation, addressInfo);
}

template<uint8_t accessWidth>
void ArcadeDebugger::ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = GetAbsoluteAddress(addr);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;

	if(addressInfo.Address >= 0 && addressInfo.Type != _romType) {
		_disassembler->InvalidateCache(addressInfo, _cpuType);
	}

	if(_traceLogger->IsEnabled()) {
		if(_isM68k) {
			_m68kTraceLogger->LogNonExec(operation, addressInfo);
		} else {
			_z80TraceLogger->LogNonExec(operation, addressInfo);
		}
	}
	_memoryAccessCounter->ProcessMemoryWrite<accessWidth>(addressInfo, _console->GetMasterClock());
	_step->ProcessCpuCycle();
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, GetAccessStep(), _breakpointManager.get(), operation, addressInfo);
}

void ArcadeDebugger::ProcessCallStackUpdates(AddressInfo& destAddr, uint32_t destPc, uint32_t sp)
{
	if(IsJumpToSub(_prevOpCode) && destPc != _prevProgramCounter + _prevOpSize) {
		uint32_t returnPc = _prevProgramCounter + _prevOpSize;
		AddressInfo src = GetAbsoluteAddress(_prevProgramCounter);
		AddressInfo ret = GetAbsoluteAddress(returnPc);
		_callstackManager->Push(src, _prevProgramCounter, destAddr, destPc, ret, returnPc, _prevStackPointer, StackFrameFlags::None);
	} else if(IsReturn(_prevOpCode)) {
		if(destPc != _prevProgramCounter + _prevOpSize) {
			_callstackManager->Pop(destAddr, destPc, sp);
		}
		if(_step->BreakAddress == (int32_t)destPc && _step->BreakStackPointer == sp) {
			_step->Break(BreakSource::CpuStep);
		}
	}
}

void ArcadeDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
	AddressInfo ret = GetAbsoluteAddress(originalPc);
	AddressInfo dest = GetAbsoluteAddress(currentPc);
	if(dest.Type == _romType && dest.Address >= 0) {
		_codeDataLogger->SetCode(dest.Address, CdlFlags::SubEntryPoint);
	}
	uint32_t sp = GetStackPointer();
	uint32_t originalSp = _isM68k ? sp + 6 : sp + 2;
	_prevStackPointer = originalSp;
	ProcessCallStackUpdates(ret, originalPc, originalSp);
	ResetPrevOpCode();

	//(There is no event viewer for these boards)
	_callstackManager->Push(ret, originalPc, dest, currentPc, ret, originalPc, originalSp, forNmi ? StackFrameFlags::Nmi : StackFrameFlags::Irq);
	_step->ProcessNmiIrq(forNmi);
}

void ArcadeDebugger::ProcessEndOfFrame()
{
	if(_stepFrameCount > 0 && --_stepFrameCount == 0) {
		_step->Break(BreakSource::PpuStep);
	}
}

void ArcadeDebugger::Run()
{
	_step.reset(new StepRequest());
	_stepClock = 0;
	_stepFrameCount = 0;
}

uint64_t ArcadeDebugger::GetClock()
{
	return _cpu->GetCycleCount();
}

void ArcadeDebugger::Step(int32_t stepCount, StepType type)
{
	StepRequest step(type);
	_stepClock = 0;
	_stepFrameCount = 0;

	switch(type) {
		case StepType::Step: step.StepCount = stepCount; break;

		case StepType::StepOut:
			step.BreakAddress = _callstackManager->GetReturnAddress();
			step.BreakStackPointer = _callstackManager->GetReturnStackPointer();
			break;

		case StepType::StepOver:
			if(IsJumpToSub(_prevOpCode)) {
				step.BreakAddress = _prevProgramCounter + _prevOpSize;
				step.BreakStackPointer = _prevStackPointer;
			} else {
				step.StepCount = 1;
			}
			break;

		case StepType::CpuCycleStep: step.CpuCycleStepCount = stepCount; break;

		//These stop before the first instruction that is run after the given time
		case StepType::PpuStep: _stepClock = GetClock() + std::max(1, stepCount); break;
		case StepType::PpuScanline: _stepClock = GetClock() + (uint64_t)stepCount * _board->GetCyclesPerScanline(); break;

		case StepType::SpecificScanline:
			step.BreakScanline = stepCount;
			if(_board->GetScanline() == (uint32_t)stepCount) {
				//Already on this line: stop on the one of the next frame
				_stepClock = GetClock() + _board->GetCyclesPerScanline() * 3 / 2;
			}
			break;

		//Stops before the first instruction after the end of a picture
		case StepType::PpuFrame: _stepFrameCount = stepCount; break;

		//See StepRequest::ProcessNmiIrq
		case StepType::RunToNmi:
		case StepType::RunToIrq: break;

		default: step.StepCount = 1; break;
	}
	_step.reset(new StepRequest(step));
}

void ArcadeDebugger::ProcessTimeSteps()
{
	if(_step->HasScanlineBreakRequest()) {
		if(GetClock() >= _stepClock && _board->GetScanline() == (uint32_t)_step->BreakScanline) {
			_step->Break(BreakSource::PpuStep);
		}
	} else if(_stepClock > 0 && GetClock() >= _stepClock) {
		_stepClock = 0;
		_step->Break(BreakSource::PpuStep);
	}
}

StepBackConfig ArcadeDebugger::GetStepBackConfig()
{
	return { GetCpuCycleCount(), _board->GetCyclesPerScanline(), _board->GetCyclesPerScanline() * _board->GetScanlineCount() };
}

void ArcadeDebugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	for(int i = 0; i < 4; i++) {
		shared_ptr<ArcadeController> controller = std::dynamic_pointer_cast<ArcadeController>(controlManager->GetControlDeviceByIndex(i));
		if(controller && inputOverrides[i].HasPressedButton()) {
			controller->SetBitValue(ArcadeController::Buttons::Button1, inputOverrides[i].A);
			controller->SetBitValue(ArcadeController::Buttons::Button2, inputOverrides[i].B);
			controller->SetBitValue(ArcadeController::Buttons::Button3, inputOverrides[i].X);
			controller->SetBitValue(ArcadeController::Buttons::Button4, inputOverrides[i].Y);
			controller->SetBitValue(ArcadeController::Buttons::Button5, inputOverrides[i].L);
			controller->SetBitValue(ArcadeController::Buttons::Button6, inputOverrides[i].R);
			controller->SetBitValue(ArcadeController::Buttons::Start, inputOverrides[i].Start);
			controller->SetBitValue(ArcadeController::Buttons::Coin, inputOverrides[i].Select);
			controller->SetBitValue(ArcadeController::Buttons::Up, inputOverrides[i].Up);
			controller->SetBitValue(ArcadeController::Buttons::Down, inputOverrides[i].Down);
			controller->SetBitValue(ArcadeController::Buttons::Left, inputOverrides[i].Left);
			controller->SetBitValue(ArcadeController::Buttons::Right, inputOverrides[i].Right);
		}
	}
	controlManager->RefreshHubState();
}

void ArcadeDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
	if(!updateDebuggerOnly) {
		if(_isM68k) {
			MdM68kState state = _cpu->GetState();
			state.PC = addr & 0xFFFFFE;
			_cpu->SetState(state);
		} else {
			_soundCpu->GetState().PC = (uint16_t)addr;
		}
	}
	_prevOpCode = ReadOpCode(addr);
	_prevProgramCounter = addr;
	_prevStackPointer = GetStackPointer();
	_prevOpSize = GetOpSize(_prevOpCode, addr);
}

uint32_t ArcadeDebugger::GetProgramCounter(bool getInstPc)
{
	return getInstPc ? _prevProgramCounter : GetCurrentPc();
}

uint64_t ArcadeDebugger::GetCpuCycleCount(bool forProfiler)
{
	return _isM68k ? _cpu->GetCycleCount() : _soundCpu->GetCycleCount();
}

void ArcadeDebugger::ResetPrevOpCode()
{
	_prevOpCode = 0;
	_prevOpSize = 0;
}

DebuggerFeatures ArcadeDebugger::GetSupportedFeatures()
{
	DebuggerFeatures features = {};
	features.RunToIrq = true;
	features.StepOver = true;
	features.StepOut = true;
	features.StepBack = _isM68k; //The Z80 runs while an instruction of the 68000 waits: the board can't be saved at this time
	features.CallStack = true;
	features.CpuCycleStep = true;
	features.ChangeProgramCounter = AllowChangeProgramCounter;

	if(_isM68k) {
		features.CpuVectors[features.CpuVectorCount++] = { "Reset", 0x04, VectorType::Indirect };
		features.CpuVectors[features.CpuVectorCount++] = { "VBlank (IRQ 2)", 0x68, VectorType::Indirect };
		features.CpuVectors[features.CpuVectorCount++] = { "IRQ 4", 0x70, VectorType::Indirect };
	} else {
		features.CpuVectors[features.CpuVectorCount++] = { "IRQ", 0x38, VectorType::Direct };
	}
	return features;
}

CallstackManager* ArcadeDebugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* ArcadeDebugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* ArcadeDebugger::GetTraceLogger()
{
	return _traceLogger;
}

ISerializable* ArcadeDebugger::GetSerializableCpu()
{
	return _isM68k ? (ISerializable*)_cpu : (ISerializable*)_soundCpu;
}

BaseState& ArcadeDebugger::GetState()
{
	if(_isM68k) {
		_m68kState = _cpu->GetState();
		return _m68kState;
	}
	return _soundCpu->GetState();
}

void ArcadeDebugger::SetCpuState(BaseState& state)
{
	if(_isM68k) {
		_cpu->SetState((MdM68kState&)state);
	} else {
		_soundCpu->GetState() = (SmsCpuState&)state;
	}
}

void ArcadeDebugger::GetPpuState(BaseState& state)
{
	(ArcadeVideoState&)state = _console->GetState().Video;
}

template void ArcadeDebugger::ProcessRead<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void ArcadeDebugger::ProcessRead<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void ArcadeDebugger::ProcessRead<4>(uint32_t addr, uint32_t value, MemoryOperationType type);

template void ArcadeDebugger::ProcessWrite<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void ArcadeDebugger::ProcessWrite<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void ArcadeDebugger::ProcessWrite<4>(uint32_t addr, uint32_t value, MemoryOperationType type);
