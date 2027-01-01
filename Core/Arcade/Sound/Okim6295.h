// license:BSD-3-Clause
// copyright-holders:Andrew Gardner, Aaron Giles
//
//Ported from MAME (src/devices/sound/okim6295.cpp and okiadpcm.cpp).
#pragma once
#include "pch.h"
#include "Utilities/ISerializable.h"

//OKI MSM6295: plays 4 samples (ADPCM, 4 bits) at the same time, for the voices and the drums
class Okim6295 final : public ISerializable
{
private:
	static constexpr int StepCount = 49;

	struct Voice
	{
		bool Playing;
		uint32_t Start;
		uint32_t Position; //In halves of bytes
		uint32_t Length;
		int32_t Volume;
		int32_t Signal;
		int32_t Step;
	};

	static int32_t _differences[StepCount * 16];

	vector<uint8_t>& _rom;
	Voice _voices[4] = {};
	int16_t _command = -1;
	bool _highRate = true;

	uint8_t ReadRom(uint32_t addr) { return _rom[(addr & 0x3FFFF) % _rom.size()]; }

public:
	Okim6295(vector<uint8_t>& rom);

	void Reset();

	uint8_t Read();
	void Write(uint8_t value);
	void SetHighRate(bool enabled) { _highRate = enabled; }

	//Cycles of the chip's clock for each sample
	uint32_t GetClocksPerSample() { return _highRate ? 132 : 165; }

	//The sum of the 4 voices (16 bits for each one)
	int32_t GenerateSample();

	void Serialize(Serializer& s) override;
};
