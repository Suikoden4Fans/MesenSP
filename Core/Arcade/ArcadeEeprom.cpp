#include "pch.h"
#include "Arcade/ArcadeEeprom.h"
#include "Utilities/Serializer.h"

ArcadeEeprom::ArcadeEeprom(bool is8Bit, uint32_t clockRate)
{
	_is8Bit = is8Bit;
	_addressBits = is8Bit ? 7 : 6;
	_clockRate = clockRate;
	memset(_data, 0xFF, Size);
}

void ArcadeEeprom::SetBusy(uint64_t clock, uint32_t microseconds)
{
	_readyClock = clock + (uint64_t)_clockRate * microseconds / 1000000;
}

void ArcadeEeprom::WriteValue(uint32_t index, uint16_t value)
{
	if(_is8Bit) {
		_data[index] = (uint8_t)value;
	} else {
		_data[index * 2] = value >> 8;
		_data[index * 2 + 1] = (uint8_t)value;
	}
}

uint16_t ArcadeEeprom::ReadValue(uint32_t index)
{
	return _is8Bit ? _data[index] : ((_data[index * 2] << 8) | _data[index * 2 + 1]);
}

void ArcadeEeprom::SetPins(bool select, bool clock, bool input, uint64_t time)
{
	//The clock comes first: when both pins change at the same time, the chip still has the old value of the select pin
	bool risingEdge = clock && !_clock;
	_clock = clock;
	if(_selected && risingEdge && (_bitCount > 0 || time >= _readyClock)) {
		ProcessBit(input, time);
	}

	if(select != _selected) {
		_selected = select;
		_bitCount = 0;
		_command = 0;
		_output = true;
	}
}

//Commands: 1 (start bit), 2 bits for the operation, the address, the value
void ArcadeEeprom::ProcessBit(bool input, uint64_t clock)
{
	uint8_t headerSize = 3 + _addressBits;
	uint8_t valueSize = _is8Bit ? 8 : 16;
	if(_bitCount == 0 && !input) {
		return;
	}

	if(_bitCount < headerSize) {
		_bitCount++;
		_command = (_command << 1) | (input ? 1 : 0);
		if(_bitCount < headerSize) {
			return;
		}

		uint32_t index = _command & ((1 << _addressBits) - 1);
		_value = 0;
		switch((_command >> _addressBits) & 0x03) {
			case 0:
				switch((_command >> (_addressBits - 2)) & 0x03) {
					case 0: _writeEnabled = false; break;
					case 2:
						if(_writeEnabled) {
							memset(_data, 0xFF, Size);
							SetBusy(clock, 8000);
						}
						break;
					case 3: _writeEnabled = true; break;
				}
				break;

			case 2:
				//A 0 comes before the value
				_value = (uint32_t)ReadValue(index) << (32 - valueSize);
				_output = false;
				break;

			case 3:
				if(_writeEnabled) {
					WriteValue(index, 0xFFFF);
					SetBusy(clock, 1000);
				}
				break;
		}
		return;
	}

	uint32_t index = _command & ((1 << _addressBits) - 1);
	uint8_t operation = (_command >> _addressBits) & 0x03;
	if(operation == 2) {
		//The value, then the rest of a register with 32 bits
		_output = (_value >> 31) != 0;
		_value = (_value << 1) | 1;
	} else if(_bitCount < headerSize + valueSize) {
		bool writeAll = operation == 0 && ((_command >> (_addressBits - 2)) & 0x03) == 1;
		_bitCount++;
		_value = (_value << 1) | (input ? 1 : 0);
		if(_bitCount == headerSize + valueSize && _writeEnabled) {
			if(operation == 1) {
				WriteValue(index, (uint16_t)_value);
				SetBusy(clock, 1750);
			} else if(writeAll) {
				//This one doesn't erase the old values before
				for(uint32_t i = 0; i < (1u << _addressBits); i++) {
					WriteValue(i, ReadValue(i) & (uint16_t)_value);
				}
				SetBusy(clock, 8000);
			}
		}
	}
}

bool ArcadeEeprom::GetOutput(uint64_t time)
{
	if(!_selected) {
		//Not connected
		return true;
	}
	//Before a command, shows if the last write is done
	return _bitCount == 0 ? time >= _readyClock : _output;
}

void ArcadeEeprom::Serialize(Serializer& s)
{
	SVArray(_data, Size);
	SV(_selected);
	SV(_clock);
	SV(_writeEnabled);
	SV(_output);
	SV(_bitCount);
	SV(_command);
	SV(_value);
	SV(_readyClock);
}
