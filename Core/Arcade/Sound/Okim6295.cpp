// license:BSD-3-Clause
// copyright-holders:Andrew Gardner, Aaron Giles
//
//Ported from MAME (src/devices/sound/okim6295.cpp and okiadpcm.cpp).
#include "pch.h"
#include "Arcade/Sound/Okim6295.h"
#include "Utilities/Serializer.h"

int32_t Okim6295::_differences[StepCount * 16] = {};

Okim6295::Okim6295(vector<uint8_t>& rom) : _rom(rom)
{
	for(int step = 0; step < StepCount; step++) {
		int32_t size = (int32_t)std::floor(16.0 * std::pow(11.0 / 10.0, (double)step));
		for(int value = 0; value < 16; value++) {
			int32_t difference = ((value & 0x04) ? size : 0) + ((value & 0x02) ? size / 2 : 0) + ((value & 0x01) ? size / 4 : 0) + size / 8;
			_differences[step * 16 + value] = (value & 0x08) ? -difference : difference;
		}
	}
}

void Okim6295::Reset()
{
	for(Voice& voice : _voices) {
		voice.Playing = false;
	}
	_command = -1;
}

uint8_t Okim6295::Read()
{
	uint8_t result = 0xF0;
	for(int i = 0; i < 4; i++) {
		result |= _voices[i].Playing ? (1 << i) : 0;
	}
	return result;
}

void Okim6295::Write(uint8_t value)
{
	static constexpr uint8_t volumes[16] = { 0x20, 0x16, 0x10, 0x0B, 0x08, 0x06, 0x04, 0x03, 0x02, 0, 0, 0, 0, 0, 0, 0 };

	if(_command >= 0) {
		//Second half of the command: the voices to start, and their volume
		uint32_t entry = _command * 8;
		for(int i = 0; i < 4; i++) {
			Voice& voice = _voices[i];
			if(!(value & (0x10 << i)) || voice.Playing) {
				continue;
			}

			uint32_t start = ((ReadRom(entry) << 16) | (ReadRom(entry + 1) << 8) | ReadRom(entry + 2)) & 0x3FFFF;
			uint32_t stop = ((ReadRom(entry + 3) << 16) | (ReadRom(entry + 4) << 8) | ReadRom(entry + 5)) & 0x3FFFF;
			if(start < stop) {
				voice.Playing = true;
				voice.Start = start;
				voice.Position = 0;
				voice.Length = 2 * (stop - start + 1);
				voice.Volume = volumes[value & 0x0F];
				voice.Signal = 0;
				voice.Step = 0;
			}
		}
		_command = -1;
	} else if(value & 0x80) {
		_command = value & 0x7F;
	} else {
		for(int i = 0; i < 4; i++) {
			if(value & (0x08 << i)) {
				_voices[i].Playing = false;
			}
		}
	}
}

int32_t Okim6295::GenerateSample()
{
	static constexpr int8_t stepChanges[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

	int32_t output = 0;
	for(Voice& voice : _voices) {
		if(!voice.Playing) {
			continue;
		}

		uint8_t value = ReadRom(voice.Start + voice.Position / 2);
		value = (voice.Position & 0x01) ? (value & 0x0F) : (value >> 4);
		voice.Signal = std::clamp(voice.Signal + _differences[voice.Step * 16 + value], -2048, 2047);
		voice.Step = std::clamp(voice.Step + stepChanges[value & 0x07], 0, StepCount - 1);

		//12-bit samples, and a maximum volume of 32
		output += voice.Signal * voice.Volume / 2;

		if(++voice.Position >= voice.Length) {
			voice.Playing = false;
		}
	}
	return output;
}

void Okim6295::Serialize(Serializer& s)
{
	for(int i = 0; i < 4; i++) {
		SVI(_voices[i].Playing);
		SVI(_voices[i].Start);
		SVI(_voices[i].Position);
		SVI(_voices[i].Length);
		SVI(_voices[i].Volume);
		SVI(_voices[i].Signal);
		SVI(_voices[i].Step);
	}
	SV(_command);
	SV(_highRate);
}
