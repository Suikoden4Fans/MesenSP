// license:BSD-3-Clause
// copyright-holders:superctr, Valley Bell
//
//Ported from MAME (src/devices/sound/qsoundhle.cpp).
#pragma once
#include "pch.h"
#include "Utilities/ISerializable.h"

//Capcom DL-1425 (QSound): a signal processor that plays 16 samples (and 3 compressed ones), with echo and a position around the
//player. This does the same calculations as the program in the chip, without running this program.
class QSound final : public ISerializable
{
public:
	//The program needs 2496 cycles of the 60 MHz clock for a sample: 24038 Hz
	static constexpr uint32_t ClockRate = 60000000;
	static constexpr uint32_t ClocksPerSample = 2496;
	static constexpr uint32_t SampleRate = ClockRate / ClocksPerSample;

private:
	//Addresses of the tables in the chip's ROM
	static constexpr uint16_t PanTable = 0x110;
	static constexpr uint16_t FilterTable = 0xD53;
	static constexpr uint16_t FilterSize = 95;
	static constexpr uint16_t FilterTable2 = 0xF2E;
	static constexpr uint16_t Filter2Left = 0xF73;
	static constexpr uint16_t Filter2Right = 0xFA4;

	static constexpr uint16_t EchoBase = 0x554;
	static constexpr uint16_t EchoBase2 = 0x53C;
	static constexpr int32_t EchoSize = 1024;
	static constexpr int32_t DelaySize = 51;

	//The values are the addresses in the chip's program: the games choose the mode with them
	enum Mode : uint16_t
	{
		Boot = 0x000,
		Init1 = 0x288,
		Init2 = 0x61A,
		Refresh1 = 0x039,
		Refresh2 = 0x04F,
		Normal1 = 0x314,
		Normal2 = 0x6B2
	};

	struct Voice
	{
		uint16_t Bank;
		int16_t Address;
		uint16_t Phase;
		uint16_t Rate;
		int16_t LoopLength;
		int16_t EndAddress;
		int16_t Volume;
		int16_t Echo;
	};

	struct AdpcmVoice
	{
		uint16_t StartAddress;
		uint16_t EndAddress;
		uint16_t Bank;
		int16_t Volume;
		uint16_t Start;
		int16_t CurrentVolume;
		int16_t StepSize;
		uint16_t CurrentAddress;
	};

	struct Filter
	{
		int32_t TapCount;
		int32_t Position;
		uint16_t Table;
		int16_t Taps[FilterSize];
		int16_t Delay[FilterSize];
	};

	struct DelayLine
	{
		int16_t Delay;
		int16_t Volume;
		int16_t WritePosition;
		int16_t ReadPosition;
		int16_t Data[DelaySize];
	};

	struct EchoState
	{
		uint16_t EndPosition;
		int16_t Feedback;
		int16_t Length;
		int16_t LastSample;
		int16_t Position;
		int16_t Data[EchoSize];
	};

	vector<uint8_t>& _rom;

	Voice _voices[16] = {};
	AdpcmVoice _adpcm[3] = {};
	uint16_t _pan[19] = {};
	int16_t _voiceOutput[19] = {};
	EchoState _echo = {};
	Filter _filters[2] = {};
	Filter _dryFilters[2] = {};
	DelayLine _wet[2] = {};
	DelayLine _dry[2] = {};

	uint16_t _dataLatch = 0;
	uint16_t _mode = Mode::Boot;
	uint16_t _nextMode = Mode::Boot;
	uint16_t _updateDelays = 0;
	uint16_t _counter = 0;
	bool _ready = false;
	int16_t _output[2] = {};

	//The calculations can overflow: 32 bits are kept
	static int32_t Add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
	static int32_t ShiftLeft2(int32_t value) { return (int32_t)((uint32_t)value << 2); }

	static int16_t ReadTable(uint16_t addr);
	uint16_t* GetRegister(uint8_t addr);

	int16_t ReadSample(uint16_t bank, uint16_t addr);
	int16_t UpdateVoice(Voice& voice, int32_t& echo);
	int16_t UpdateAdpcm(AdpcmVoice& voice, int16_t sample, bool secondHalf);
	int16_t ApplyEcho(int32_t input);
	static int32_t ApplyFilter(Filter& filter, int16_t input);
	static int32_t ApplyDelay(DelayLine& line, int32_t input);

	void Initialize();
	void LoadFilters(Filter (&filters)[2], int32_t tapCount);
	void UpdateSample();

public:
	QSound(vector<uint8_t>& rom);

	void Reset();

	//0-1: value, 2: register (writes the value)
	void Write(uint8_t port, uint8_t value);
	uint8_t Read() { return _ready ? 0x80 : 0x00; }

	void GenerateSample(int16_t& left, int16_t& right);

	void Serialize(Serializer& s) override;
};
