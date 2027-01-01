#include "pch.h"
#include "Arcade/ArcadeZ80.h"
#include "Arcade/ArcadeBoard.h"
#include "Shared/Emulator.h"
#include "Shared/EventType.h"
#include "Shared/MemoryOperationType.h"
#include "Utilities/Serializer.h"
#include "Shared/Processors/Z80/Z80Engine.inl"

void ArcadeZ80::Init(Emulator* emu, ArcadeBoard* board)
{
	_emu = emu;
	_board = board;
	_state = {};
	_state.SP = 0xFFFF;
	_state.A = 0xFF;
	_state.Flags = 0xFF;
	_clock = 0;
}

void ArcadeZ80::Reset()
{
	_state.PC = 0;
	_state.I = 0;
	_state.R = 0;
	_state.IFF1 = false;
	_state.IFF2 = false;
	_state.IM = 0;
	_state.Halted = false;
	_state.NmiPending = false;
	_state.ActiveIrqs = 0;
	_state.FlagsChanged = 0;
}

void ArcadeZ80::SetIrq(bool active)
{
	if(active) {
		SetIrqSource(SmsIrqSource::Vdp);
	} else {
		ClearIrqSource(SmsIrqSource::Vdp);
	}
}

template<MemoryOperationType type>
uint8_t ArcadeZ80::BusRead(uint16_t addr)
{
	uint8_t value = type == MemoryOperationType::ExecOpCode ? _board->SoundReadOpCode(addr) : _board->SoundRead(addr);
	_emu->ProcessMemoryRead<CpuType::ArcadeZ80>(addr, value, type);
	return value;
}

uint8_t ArcadeZ80::BusReadPrefixedOpCode(uint16_t addr)
{
	uint8_t value = _board->SoundReadOpCode(addr);
	_emu->ProcessMemoryRead<CpuType::ArcadeZ80>(addr, value, MemoryOperationType::ExecOperand);
	return value;
}

void ArcadeZ80::BusWrite(uint16_t addr, uint8_t value)
{
	if(_emu->ProcessMemoryWrite<CpuType::ArcadeZ80>(addr, value, MemoryOperationType::Write)) {
		_board->SoundWrite(addr, value);
	}
}

void ArcadeZ80::OnInstruction()
{
	_emu->ProcessInstruction<CpuType::ArcadeZ80>();
}

void ArcadeZ80::OnHaltedCycle()
{
	_emu->ProcessHaltedCpu<CpuType::ArcadeZ80>();
}

void ArcadeZ80::OnHaltStarted()
{
	_emu->ProcessEvent(EventType::HaltStarted, CpuType::ArcadeZ80);
}

void ArcadeZ80::OnHaltEnded()
{
	_emu->ProcessEvent(EventType::HaltEnded, CpuType::ArcadeZ80);
}

void ArcadeZ80::OnInterruptAccepted(uint16_t originalPc, uint16_t handlerPc, bool nmi)
{
	_board->SoundInterruptAccepted();
	_emu->ProcessInterrupt<CpuType::ArcadeZ80>(originalPc, handlerPc, nmi);
}

void ArcadeZ80::Serialize(Serializer& s)
{
	SV(_state.CycleCount);
	SV(_state.PC);
	SV(_state.SP);
	SV(_state.A);
	SV(_state.Flags);
	SV(_state.B);
	SV(_state.C);
	SV(_state.D);
	SV(_state.E);
	SV(_state.H);
	SV(_state.L);
	SV(_state.IXL);
	SV(_state.IXH);
	SV(_state.IYL);
	SV(_state.IYH);
	SV(_state.I);
	SV(_state.R);
	SV(_state.AltA);
	SV(_state.AltFlags);
	SV(_state.AltB);
	SV(_state.AltC);
	SV(_state.AltD);
	SV(_state.AltE);
	SV(_state.AltH);
	SV(_state.AltL);
	SV(_state.ActiveIrqs);
	SV(_state.NmiLevel);
	SV(_state.NmiPending);
	SV(_state.Halted);
	SV(_state.IFF1);
	SV(_state.IFF2);
	SV(_state.IM);
	SV(_state.FlagsChanged);
	SV(_state.WZ);
	SV(_cbAddress);
	SV(_ldIrEndCycle);
	SV(_clock);
}

template class Z80Engine<ArcadeZ80>;
