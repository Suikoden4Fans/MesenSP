#pragma once
#include "pch.h"
#include "Utilities/ISerializable.h"

//M48T35: 32 KB of memory with a battery, with the date and the time in its last 8 bytes
class ArcadeClockChip final : public ISerializable
{
public:
	static constexpr uint32_t Size = 0x8000;

private:
	static constexpr uint32_t ControlAddress = 0x7FF8;
	static constexpr uint8_t WriteFlag = 0x80;
	static constexpr uint8_t ReadFlag = 0x40;
	static constexpr uint8_t StopFlag = 0x80; //In the seconds

	uint8_t _data[Size] = {};
	uint32_t _clockRate = 0;
	uint64_t _nextSecondClock = 0;

	//Seconds, minutes, hours, day of the week, day, month, year
	uint8_t _time[7] = {};
	uint8_t _control = 0;
	bool _stopped = false;

	void AddSecond();
	void StoreTime();
	void LoadTime();

public:
	ArcadeClockChip(uint32_t clockRate);

	uint8_t* GetData() { return _data; }

	//Same order as the registers. The values aren't BCD.
	void SetTime(const vector<uint8_t>& time);
	static vector<uint8_t> GetCurrentTime();

	void Run(uint64_t clock);
	uint8_t Read(uint32_t addr) { return _data[addr]; }
	void Write(uint32_t addr, uint8_t value);

	void Serialize(Serializer& s) override;
};
