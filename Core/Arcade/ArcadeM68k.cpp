#include "pch.h"
#include "Arcade/ArcadeM68k.h"
#include "Arcade/ArcadeBoard.h"
#include "MD/MdM68k.h"
#include "Shared/CheatManager.h"
#include "Shared/Emulator.h"
#include "Shared/MemoryOperationType.h"
#include "Utilities/Serializer.h"

void ArcadeM68k::Init(Emulator* emu, ArcadeBoard* board)
{
	_emu = emu;
	_board = board;
}

void ArcadeM68k::PowerOn()
{
	_cycleCount = 0;
	_lastAcknowledgeClock = 0;
	M68kCore::PowerOn();
	M68kCore::Reset();
}

void ArcadeM68k::Exec()
{
	Step();
	_board->Run(_cycleCount);
}

void ArcadeM68k::Idle(uint32_t clocks)
{
	_cycleCount += clocks;
}

void ArcadeM68k::Wait(uint32_t clocks)
{
	_cycleCount += clocks;
}

uint16_t ArcadeM68k::BusRead(bool upper, bool lower, uint32_t address, M68kAccess accessType)
{
	uint32_t addr = address & 0xFFFFFE;
	uint16_t value = _board->Read(addr, (upper ? 0xFF00 : 0) | (lower ? 0x00FF : 0));
	if(addr < 0x400000 && _emu->GetCheatManager()->HasCheats<CpuType::ArcadeM68k>()) {
		uint8_t high = value >> 8;
		uint8_t low = (uint8_t)value;
		_emu->GetCheatManager()->ApplyCheat<CpuType::ArcadeM68k>(addr, high);
		_emu->GetCheatManager()->ApplyCheat<CpuType::ArcadeM68k>(addr | 1, low);
		value = (high << 8) | low;
	}
	MemoryOperationType opType = accessType == M68kAccess::Program ? MemoryOperationType::ExecOperand : MemoryOperationType::Read;
	if(upper && lower) {
		_emu->ProcessMemoryRead<CpuType::ArcadeM68k, 2>(addr, value, opType);
	} else {
		uint8_t byte = upper ? (value >> 8) : (uint8_t)value;
		_emu->ProcessMemoryRead<CpuType::ArcadeM68k, 1>(addr | (lower ? 1 : 0), byte, opType);
	}
	return value;
}

void ArcadeM68k::BusWrite(bool upper, bool lower, uint32_t address, uint16_t data, M68kAccess accessType)
{
	uint32_t addr = address & 0xFFFFFE;
	if(upper && lower) {
		if(!_emu->ProcessMemoryWrite<CpuType::ArcadeM68k, 2>(addr, data, MemoryOperationType::Write)) {
			return;
		}
	} else {
		//The same byte is on both halves of the bus
		uint8_t byte = upper ? (data >> 8) : (uint8_t)data;
		if(!_emu->ProcessMemoryWrite<CpuType::ArcadeM68k, 1>(addr | (lower ? 1 : 0), byte, MemoryOperationType::Write)) {
			return;
		}
		data = (byte << 8) | byte;
	}
	_board->Write(addr, data, (upper ? 0xFF00 : 0) | (lower ? 0x00FF : 0));
}

uint16_t ArcadeM68k::Peek(uint32_t address)
{
	return _board->Peek(address & 0xFFFFFE);
}

uint32_t ArcadeM68k::AcknowledgeInterrupt(uint8_t level)
{
	_board->AcknowledgeInterrupt(level);
	return M68kCore::AcknowledgeInterrupt(level);
}

void ArcadeM68k::OnInstructionStart()
{
	_emu->ProcessInstruction<CpuType::ArcadeM68k>();
}

void ArcadeM68k::OnInterruptTaken(uint32_t originalPc, uint32_t handlerPc)
{
	_emu->ProcessInterrupt<CpuType::ArcadeM68k>(originalPc, handlerPc, false);
}

MdM68kState ArcadeM68k::GetState()
{
	return MdM68k::BuildState(*this, _cycleCount);
}

void ArcadeM68k::SetState(MdM68kState& state)
{
	MdM68k::ApplyState(*this, state);
}

void ArcadeM68k::Serialize(Serializer& s)
{
	ares::M68000::Registers& reg = RawState();
	for(int i = 0; i < 8; i++) {
		uint32_t d = reg.d[i];
		uint32_t a = reg.a[i];
		SVI(d);
		SVI(a);
		if(!s.IsSaving()) {
			reg.d[i] = d;
			reg.a[i] = a;
		}
	}
	uint32_t sp = reg.sp;
	uint32_t pc = reg.pc;
	uint8_t mask = reg.i;
	uint16_t irc = reg.irc;
	uint16_t ir = reg.ir;
	uint16_t ird = reg.ird;
	SV(sp);
	SV(pc);
	SV(reg.c);
	SV(reg.v);
	SV(reg.z);
	SV(reg.n);
	SV(reg.x);
	SV(mask);
	SV(reg.s);
	SV(reg.t);
	SV(irc);
	SV(ir);
	SV(ird);
	SV(reg.stop);
	SV(reg.reset);
	SV(RawIrqLevel());
	SV(RawNmiPending());
	SV(RawHalted());
	SV(_cycleCount);
	if(!s.IsSaving()) {
		reg.sp = sp;
		reg.pc = pc;
		reg.i = mask;
		reg.irc = irc;
		reg.ir = ir;
		reg.ird = ird;
	}
}
