#pragma once
#include "pch.h"
#include "MD/M68k/M68kCore.h"
#include "MD/MdTypes.h"
#include "Utilities/ISerializable.h"

class Emulator;
class ArcadeBoard;

//The main processor: the 68000 of the Mega Drive (M68kCore) with the board's memory. Its cycles are the time of the whole board.
class ArcadeM68k final : public M68kCore, public ISerializable
{
private:
	Emulator* _emu = nullptr;
	ArcadeBoard* _board = nullptr;
	uint64_t _cycleCount = 0;
	uint64_t _lastAcknowledgeClock = 0;

public:
	void Init(Emulator* emu, ArcadeBoard* board);
	void PowerOn();

	void Exec();

	uint64_t GetCycleCount() { return _cycleCount; }

	MdM68kState GetState();
	void SetState(MdM68kState& state);

	void Idle(uint32_t clocks) override;
	void Wait(uint32_t clocks) override;
	uint16_t BusRead(bool upper, bool lower, uint32_t address, M68kAccess accessType) override;
	void BusWrite(bool upper, bool lower, uint32_t address, uint16_t data, M68kAccess accessType) override;
	uint16_t Peek(uint32_t address) override;
	uint32_t AcknowledgeInterrupt(uint8_t level) override;
	void OnInstructionStart() override;
	void OnInterruptTaken(uint32_t originalPc, uint32_t handlerPc) override;

	void Serialize(Serializer& s) override;
};
