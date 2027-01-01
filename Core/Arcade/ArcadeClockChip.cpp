#include "pch.h"
#include <ctime>
#include "Arcade/ArcadeClockChip.h"
#include "Utilities/Serializer.h"

ArcadeClockChip::ArcadeClockChip(uint32_t clockRate)
{
	_clockRate = clockRate;
	_nextSecondClock = clockRate;
	SetTime({ 0, 0, 0, 7, 1, 1, 0 });
}

vector<uint8_t> ArcadeClockChip::GetCurrentTime()
{
	time_t now = std::time(nullptr);
	tm local = {};
#ifdef _MSC_VER
	localtime_s(&local, &now);
#else
	localtime_r(&now, &local);
#endif
	return {
		(uint8_t)std::min(local.tm_sec, 59), (uint8_t)local.tm_min, (uint8_t)local.tm_hour, (uint8_t)(local.tm_wday + 1), (uint8_t)local.tm_mday, (uint8_t)(local.tm_mon + 1), (uint8_t)(local.tm_year % 100)
	};
}

void ArcadeClockChip::SetTime(const vector<uint8_t>& time)
{
	for(size_t i = 0; i < 7 && i < time.size(); i++) {
		_time[i] = time[i];
	}
	StoreTime();
}

void ArcadeClockChip::StoreTime()
{
	_data[ControlAddress] = _control;
	for(int i = 0; i < 7; i++) {
		_data[ControlAddress + 1 + i] = ((_time[i] / 10) << 4) | (_time[i] % 10);
	}
	if(_stopped) {
		_data[ControlAddress + 1] |= StopFlag;
	}
}

void ArcadeClockChip::LoadTime()
{
	static constexpr uint8_t masks[7] = { 0x7F, 0x7F, 0x3F, 0x07, 0x3F, 0x1F, 0xFF };
	for(int i = 0; i < 7; i++) {
		uint8_t value = _data[ControlAddress + 1 + i] & masks[i];
		_time[i] = (value >> 4) * 10 + (value & 0x0F);
	}
	_stopped = _data[ControlAddress + 1] & StopFlag;
}

void ArcadeClockChip::AddSecond()
{
	static constexpr uint8_t daysInMonth[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	if(_stopped || (_control & WriteFlag)) {
		return;
	}

	if(++_time[0] >= 60) {
		_time[0] = 0;
		if(++_time[1] >= 60) {
			_time[1] = 0;
			if(++_time[2] >= 24) {
				_time[2] = 0;
				_time[3] = _time[3] >= 7 ? 1 : _time[3] + 1;
				uint8_t dayCount = _time[5] >= 1 && _time[5] <= 12 ? daysInMonth[_time[5] - 1] : 31;
				if(_time[5] == 2 && (_time[6] % 4) == 0) {
					dayCount++;
				}
				if(++_time[4] > dayCount) {
					_time[4] = 1;
					if(++_time[5] > 12) {
						_time[5] = 1;
						_time[6] = (_time[6] + 1) % 100;
					}
				}
			}
		}
	}

	if(!(_control & ReadFlag)) {
		StoreTime();
	}
}

void ArcadeClockChip::Run(uint64_t clock)
{
	while(clock >= _nextSecondClock) {
		_nextSecondClock += _clockRate;
		AddSecond();
	}
}

void ArcadeClockChip::Write(uint32_t addr, uint8_t value)
{
	if(addr == ControlAddress) {
		if((_control & WriteFlag) && !(value & WriteFlag)) {
			LoadTime();
		}
		bool wasReading = _control & ReadFlag;
		_control = value;
		if(wasReading && !(value & WriteFlag)) {
			StoreTime();
		}
	}
	_data[addr] = value;
}

void ArcadeClockChip::Serialize(Serializer& s)
{
	SVArray(_data, Size);
	SV(_nextSecondClock);
	SVArray(_time, 7);
	SV(_control);
	SV(_stopped);
}
