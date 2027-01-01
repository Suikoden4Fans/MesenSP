#pragma once
#include "pch.h"
#include "Shared/Processors/Z80/Z80Engine.h"
#include "Utilities/ISerializable.h"

class Emulator;
class ArcadeBoard;

//The sound processor: the Z80 of the other consoles (Z80Engine) with the board's memory. It runs after the 68000: until the time of
//each access of the 68000 that it can see, and at the end of each picture.
class ArcadeZ80 final : public Z80Engine<ArcadeZ80>, public ISerializable
{
	friend class Z80Engine<ArcadeZ80>;

private:
	//The instructions of some games are encrypted in another way than their data
	static constexpr bool HasSeparateOpCodes = true;

	Emulator* _emu = nullptr;
	ArcadeBoard* _board = nullptr;
	uint64_t _clock = 0;

	//Z80Engine host interface
	template<MemoryOperationType type>
	__forceinline uint8_t BusRead(uint16_t addr);
	__forceinline void BusWrite(uint16_t addr, uint8_t value);
	__forceinline uint8_t BusReadPrefixedOpCode(uint16_t addr);
	uint8_t BusReadPort(uint8_t port) { return 0xFF; }
	void BusWritePort(uint8_t port, uint8_t value) {}
	__forceinline void OnExecCycles(uint8_t cycles) { _clock += cycles; }
	uint8_t GetInterruptDataBus() { return 0xFF; }
	bool HasNmosLdIrQuirk() { return true; }
	__forceinline void OnInstruction();
	void OnHaltedCycle();
	void OnHaltStarted();
	void OnHaltEnded();
	void OnInterruptAccepted(uint16_t originalPc, uint16_t handlerPc, bool nmi);

public:
	void Init(Emulator* emu, ArcadeBoard* board);
	void Reset();

	uint64_t GetClock() { return _clock; }
	void SetIrq(bool active);

	void RunInstruction() { Exec(); }

	void Serialize(Serializer& s) override;
};
