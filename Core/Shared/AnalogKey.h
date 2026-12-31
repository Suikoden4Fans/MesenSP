#pragma once
#include "pch.h"

class Emulator;

//A key of the settings for a stick or a trigger: a key that is only pressed or not, or a part of an axis of a gamepad
class AnalogKey
{
private:
	uint16_t _key = 0;
	uint16_t _axisKey = 0; //0 for keys that are only pressed or not
	int _sign = 0; //0: trigger

public:
	AnalogKey() = default;
	explicit AnalogKey(uint16_t key);

	//Returns a value between 0 (not used) and 1
	double GetPosition(Emulator* emu) const;
};
