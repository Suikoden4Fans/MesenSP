#pragma once
#include "pch.h"
#include "Arcade/ArcadeTypes.h"
#include "Arcade/ArcadeGameList.h"
#include "Debugger/DebugTypes.h"
#include "Utilities/ISerializable.h"

//An arcade board: everything that is connected to the 68000 (main processor) and to the Z80 (sound processor). The time is counted in
//cycles of the 68000.
class ArcadeBoard : public ISerializable
{
public:
	virtual ~ArcadeBoard() {}

	virtual void PowerOn() = 0;

	//Clock speeds of the processors, and the length of a picture in cycles of the 68000
	virtual uint32_t GetClockRate() = 0;
	virtual uint32_t GetSoundClockRate() = 0;
	virtual double GetFps() = 0;

	//68000. The address is even, and the mask has the bytes that are used.
	virtual uint16_t Read(uint32_t addr, uint16_t mask) = 0;
	virtual void Write(uint32_t addr, uint16_t value, uint16_t mask) = 0;
	virtual uint16_t Peek(uint32_t addr) = 0;
	virtual void AcknowledgeInterrupt(uint8_t level) = 0;

	//Called after each instruction of the 68000
	__forceinline void Run(uint64_t clock)
	{
		if(clock >= _nextEventClock) {
			ProcessEvents(clock);
		}
	}

	//Called at the end of a picture, to run the sound processor until this time
	virtual void EndFrame() = 0;

	//Z80
	virtual uint8_t SoundRead(uint16_t addr) = 0;
	virtual uint8_t SoundReadOpCode(uint16_t addr) = 0;
	virtual void SoundWrite(uint16_t addr, uint8_t value) = 0;
	virtual uint8_t SoundPeek(uint16_t addr) = 0;
	virtual uint8_t SoundPeekOpCode(uint16_t addr) = 0;
	virtual void SoundInterruptAccepted() = 0;

	//Picture
	virtual uint16_t* GetFrameBuffer() = 0;
	virtual uint32_t GetFrameCount() = 0;
	virtual uint32_t GetWidth() = 0;
	virtual uint32_t GetHeight() = 0;
	virtual uint32_t GetScanline() = 0;
	virtual uint32_t GetCycle() = 0;
	virtual uint32_t GetScanlineCount() = 0;
	virtual uint32_t GetCyclesPerScanline() = 0;
	virtual uint32_t GetFirstScanline() = 0;

	//Saved data
	virtual void LoadBattery() = 0;
	virtual void SaveBattery() = 0;

	//Debugger
	virtual AddressInfo GetAbsoluteAddress(uint32_t addr) = 0;
	virtual AddressInfo GetSoundAbsoluteAddress(uint16_t addr) = 0;
	virtual int32_t GetRelativeAddress(AddressInfo& absAddress) = 0;
	virtual int32_t GetSoundRelativeAddress(AddressInfo& absAddress) = 0;
	virtual void DebugWrite(uint32_t addr, uint8_t value) = 0;
	virtual void DebugSoundWrite(uint16_t addr, uint8_t value) = 0;
	virtual void GetState(ArcadeState& state) = 0;

protected:
	uint64_t _nextEventClock = 0;

	virtual void ProcessEvents(uint64_t clock) = 0;
};
