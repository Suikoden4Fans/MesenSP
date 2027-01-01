#pragma once
#include "pch.h"
#include "Utilities/ISerializable.h"

//93C46: 128 bytes (or 64 words) of memory for the settings and the best scores, connected with 3 wires and one output
class ArcadeEeprom final : public ISerializable
{
public:
	static constexpr uint32_t Size = 128;

private:
	uint8_t _data[Size] = {};
	bool _is8Bit = false;
	uint8_t _addressBits = 0;
	uint32_t _clockRate = 0;

	bool _selected = false;
	bool _clock = false;
	bool _writeEnabled = false;
	bool _output = true;
	uint8_t _bitCount = 0;
	uint16_t _command = 0;
	uint32_t _value = 0;
	uint64_t _readyClock = 0;

	void WriteValue(uint32_t index, uint16_t value);
	uint16_t ReadValue(uint32_t index);
	void SetBusy(uint64_t clock, uint32_t microseconds);
	void ProcessBit(bool input, uint64_t clock);

public:
	//The clock rate is the one of the times given to the other functions
	ArcadeEeprom(bool is8Bit, uint32_t clockRate);

	uint8_t* GetData() { return _data; }

	void SetPins(bool select, bool clock, bool input, uint64_t time);
	bool GetOutput(uint64_t time);

	void Serialize(Serializer& s) override;
};
