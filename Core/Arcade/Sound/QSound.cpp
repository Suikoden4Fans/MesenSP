// license:BSD-3-Clause
// copyright-holders:superctr, Valley Bell
//
//Ported from MAME (src/devices/sound/qsoundhle.cpp).
#include "pch.h"
#include "Arcade/Sound/QSound.h"
#include "Arcade/Sound/QSoundTables.h"
#include "Utilities/Serializer.h"

QSound::QSound(vector<uint8_t>& rom) : _rom(rom)
{
}

void QSound::Reset()
{
	_ready = false;
	_output[0] = 0;
	_output[1] = 0;
	_mode = Mode::Boot;
	_counter = 0;
}

//The filters in the chip's ROM
int16_t QSound::ReadTable(uint16_t addr)
{
	if(addr >= FilterTable2 && addr < FilterTable2 + 209) {
		return QSoundTables::Filters2[addr - FilterTable2];
	} else if(addr >= FilterTable && addr < FilterTable + 5 * FilterSize) {
		return QSoundTables::Filters[addr - FilterTable];
	}
	return 0;
}

//Returns the register's variable, or null. The values are written directly in the memory of the program.
uint16_t* QSound::GetRegister(uint8_t addr)
{
	if(addr < 0x80) {
		Voice& voice = _voices[addr >> 3];
		switch(addr & 0x07) {
			case 0: return &_voices[((addr >> 3) + 1) & 0x0F].Bank; //Bank of the next voice
			case 1: return (uint16_t*)&voice.Address;
			case 2: return &voice.Rate;
			case 3: return &voice.Phase;
			case 4: return (uint16_t*)&voice.LoopLength;
			case 5: return (uint16_t*)&voice.EndAddress;
			case 6: return (uint16_t*)&voice.Volume;
			default: return nullptr;
		}
	} else if(addr < 0x93) {
		return &_pan[addr - 0x80];
	} else if(addr >= 0xBA && addr < 0xCA) {
		return (uint16_t*)&_voices[addr - 0xBA].Echo;
	} else if(addr >= 0xCA && addr < 0xD6) {
		AdpcmVoice& voice = _adpcm[(addr - 0xCA) >> 2];
		switch((addr - 0xCA) & 0x03) {
			case 0: return &voice.StartAddress;
			case 1: return &voice.EndAddress;
			case 2: return &voice.Bank;
			default: return (uint16_t*)&voice.Volume;
		}
	}

	switch(addr) {
		case 0x93: return (uint16_t*)&_echo.Feedback;
		case 0xD6:
		case 0xD7:
		case 0xD8: return &_adpcm[addr - 0xD6].Start;
		case 0xD9: return &_echo.EndPosition;
		case 0xDA: return &_filters[0].Table;
		case 0xDB: return &_dryFilters[0].Table;
		case 0xDC: return &_filters[1].Table;
		case 0xDD: return &_dryFilters[1].Table;
		case 0xDE: return (uint16_t*)&_wet[0].Delay;
		case 0xDF: return (uint16_t*)&_dry[0].Delay;
		case 0xE0: return (uint16_t*)&_wet[1].Delay;
		case 0xE1: return (uint16_t*)&_dry[1].Delay;
		case 0xE2: return &_updateDelays;
		case 0xE3: return &_nextMode;
		case 0xE4: return (uint16_t*)&_wet[0].Volume;
		case 0xE5: return (uint16_t*)&_dry[0].Volume;
		case 0xE6: return (uint16_t*)&_wet[1].Volume;
		case 0xE7: return (uint16_t*)&_dry[1].Volume;
		default: return nullptr;
	}
}

void QSound::Write(uint8_t port, uint8_t value)
{
	switch(port) {
		case 0: _dataLatch = (_dataLatch & 0x00FF) | (value << 8); break;
		case 1: _dataLatch = (_dataLatch & 0xFF00) | value; break;
		case 2: {
			uint16_t* reg = GetRegister(value);
			if(reg) {
				*reg = _dataLatch;
			}
			_ready = false;
			break;
		}
	}
}

int16_t QSound::ReadSample(uint16_t bank, uint16_t addr)
{
	uint32_t romAddr = ((bank & 0x7FFF) << 16) | addr;
	return (int16_t)(_rom[romAddr % _rom.size()] << 8);
}

void QSound::Initialize()
{
	//The program needs 4 samples for this, with the filters
	if(_counter >= 2) {
		_counter = 0;
		_mode = _nextMode;
		return;
	} else if(_counter == 1) {
		_counter++;
		return;
	}

	bool secondMode = _mode == Mode::Init2;
	memset(_voices, 0, sizeof(_voices));
	memset(_adpcm, 0, sizeof(_adpcm));
	memset(_filters, 0, sizeof(_filters));
	memset(_dryFilters, 0, sizeof(_dryFilters));
	memset(_wet, 0, sizeof(_wet));
	memset(_dry, 0, sizeof(_dry));
	memset(&_echo, 0, sizeof(_echo));
	memset(_voiceOutput, 0, sizeof(_voiceOutput));
	for(uint16_t& pan : _pan) {
		pan = PanTable + 0x10;
	}
	for(Voice& voice : _voices) {
		voice.Bank = 0x8000;
	}
	for(AdpcmVoice& voice : _adpcm) {
		voice.Bank = 0x8000;
	}

	if(!secondMode) {
		_dry[0].Delay = 46;
		_dry[1].Delay = 48;
		_filters[0].Table = FilterTable + FilterSize;
		_filters[1].Table = FilterTable + FilterSize * 2;
		_echo.EndPosition = EchoBase + 6;
		_nextMode = Mode::Refresh1;
	} else {
		_wet[0].Delay = 1;
		_filters[0].Table = Filter2Left;
		_filters[1].Table = Filter2Right;
		_dryFilters[0].Table = Filter2Left;
		_dryFilters[1].Table = Filter2Right;
		_echo.EndPosition = EchoBase2 + 6;
		_nextMode = Mode::Refresh2;
	}

	for(int i = 0; i < 2; i++) {
		_wet[i].Volume = 0x3FFF;
		_dry[i].Volume = 0x3FFF;
	}
	_updateDelays = 1;
	_ready = false;
	_counter = 1;
}

void QSound::LoadFilters(Filter (&filters)[2], int32_t tapCount)
{
	for(Filter& filter : filters) {
		filter.Position = 0;
		filter.TapCount = tapCount;
		for(int i = 0; i < tapCount; i++) {
			filter.Taps[i] = ReadTable(filter.Table + i);
		}
	}
}

int16_t QSound::UpdateVoice(Voice& voice, int32_t& echo)
{
	int16_t output = (voice.Volume * ReadSample(voice.Bank, voice.Address)) >> 14;
	echo = Add(echo, ShiftLeft2(output * voice.Echo));

	int32_t position = voice.Rate + ((voice.Address * 0x1000) | (voice.Phase >> 4));
	if((position >> 12) >= voice.EndAddress) {
		position -= voice.LoopLength * 0x1000;
	}
	position = std::clamp(position, -0x8000000, 0x7FFFFFF);
	voice.Address = (int16_t)(position >> 12);
	voice.Phase = (uint16_t)(position << 4);
	return output;
}

int16_t QSound::UpdateAdpcm(AdpcmVoice& voice, int16_t sample, bool secondHalf)
{
	int8_t step;
	if(!secondHalf) {
		if(voice.CurrentAddress == voice.EndAddress) {
			voice.CurrentVolume = 0;
		}
		if(voice.Start) {
			sample = 0;
			voice.Start = 0;
			voice.StepSize = 10;
			voice.CurrentVolume = voice.Volume;
			voice.CurrentAddress = voice.StartAddress;
		}
		step = (int8_t)(ReadSample(voice.Bank, voice.CurrentAddress) >> 8);
	} else {
		step = (int8_t)(ReadSample(voice.Bank, voice.CurrentAddress++) >> 4);
	}
	step >>= 4;

	int32_t delta = ((1 + std::abs(step << 1)) * voice.StepSize) >> 1;
	if(step <= 0) {
		delta = -delta;
	}
	delta = std::clamp(delta + sample, -32768, 32767);

	int32_t stepSize = (QSoundTables::AdpcmSteps[8 + step] * voice.StepSize) >> 6;
	voice.StepSize = (int16_t)std::clamp(stepSize, 1, 2000);
	return (int16_t)((delta * voice.CurrentVolume) >> 16);
}

int16_t QSound::ApplyEcho(int32_t input)
{
	//Average of the last 2 samples
	int32_t oldSample = _echo.Data[_echo.Position];
	int32_t lastSample = _echo.LastSample;
	_echo.LastSample = (int16_t)oldSample;
	oldSample = (oldSample + lastSample) >> 1;

	int32_t newSample = Add(input, ShiftLeft2(oldSample * _echo.Feedback));
	_echo.Data[_echo.Position++] = (int16_t)(newSample >> 16);
	if(_echo.Position >= _echo.Length) {
		_echo.Position = 0;
	}
	return (int16_t)oldSample;
}

int32_t QSound::ApplyFilter(Filter& filter, int16_t input)
{
	int32_t output = 0;
	int32_t tap = 0;
	for(; tap < filter.TapCount - 1; tap++) {
		output = Add(output, -ShiftLeft2(filter.Taps[tap] * filter.Delay[filter.Position++]));
		if(filter.Position >= filter.TapCount - 1) {
			filter.Position = 0;
		}
	}
	output = Add(output, -ShiftLeft2(filter.Taps[tap] * input));

	filter.Delay[filter.Position++] = input;
	if(filter.Position >= filter.TapCount - 1) {
		filter.Position = 0;
	}
	return output;
}

int32_t QSound::ApplyDelay(DelayLine& line, int32_t input)
{
	line.Data[line.WritePosition++] = (int16_t)(input >> 16);
	if(line.WritePosition >= DelaySize) {
		line.WritePosition = 0;
	}

	int32_t output = line.Data[line.ReadPosition++] * line.Volume;
	if(line.ReadPosition >= DelaySize) {
		line.ReadPosition = 0;
	}
	return output;
}

void QSound::UpdateSample()
{
	_ready = true;

	int32_t echoLength = (int16_t)(_echo.EndPosition - (_mode == Mode::Normal2 ? EchoBase2 : EchoBase));
	_echo.Length = (int16_t)std::clamp(echoLength, 0, EchoSize);

	int32_t echoInput = 0;
	for(int i = 0; i < 16; i++) {
		_voiceOutput[i] = UpdateVoice(_voices[i], echoInput);
	}

	//Only one of the 3 compressed voices for each sample: 8 KHz
	int adpcmVoice = _counter % 3;
	_voiceOutput[16 + adpcmVoice] = UpdateAdpcm(_adpcm[adpcmVoice], _voiceOutput[16 + adpcmVoice], _counter >= 3);

	int16_t echo = ApplyEcho(echoInput);
	for(int channel = 0; channel < 2; channel++) {
		//The echo is in the part without filter on the left side, and in the part with the filter on the right side
		int64_t wetSum = channel == 1 ? echo * 0x4000 : 0;
		int64_t drySum = channel == 0 ? echo * 0x4000 : 0;
		for(int i = 0; i < 19; i++) {
			//Positions 0 - 32: with the effect, 48 - 80: without
			uint16_t pan = _pan[i] - PanTable;
			if(pan <= 32) {
				uint16_t position = channel == 0 ? pan : 32 - pan;
				drySum -= _voiceOutput[i] * QSoundTables::DryLevels[position];
				wetSum -= _voiceOutput[i] * QSoundTables::WetLevels[position];
			} else if(pan >= 48 && pan <= 80) {
				uint16_t position = channel == 0 ? pan - 48 : 80 - pan;
				drySum -= _voiceOutput[i] * QSoundTables::LinearLevels[position];
			}
		}
		int32_t dry = (int32_t)std::clamp<int64_t>(drySum, -0x1FFFFFFF, 0x1FFFFFFF) * 4;
		int32_t wet = (int32_t)std::clamp<int64_t>(wetSum, -0x1FFFFFFF, 0x1FFFFFFF) * 4;

		wet = ApplyFilter(_filters[channel], (int16_t)(wet >> 16));
		if(_mode == Mode::Normal2) {
			dry = ApplyFilter(_dryFilters[channel], (int16_t)(dry >> 16));
		}

		int32_t output = ApplyDelay(_wet[channel], wet) + ApplyDelay(_dry[channel], dry);
		output = (output + 0x2000) & ~0x3FFF;
		_output[channel] = (int16_t)std::clamp(output >> 14, -0x7FFF, 0x7FFF);

		if(_updateDelays) {
			for(DelayLine* line : { &_wet[channel], &_dry[channel] }) {
				int16_t position = (line->WritePosition - line->Delay) % DelaySize;
				line->ReadPosition = position < 0 ? position + DelaySize : position;
			}
		}
	}
	_updateDelays = 0;

	//The program looks for another mode every 6 samples
	if(++_counter > 5) {
		_counter = 0;
		_mode = _nextMode;
	}
}

void QSound::GenerateSample(int16_t& left, int16_t& right)
{
	switch(_mode) {
		default: Initialize(); break;
		case Mode::Refresh1:
			LoadFilters(_filters, FilterSize);
			_mode = _nextMode = Mode::Normal1;
			break;
		case Mode::Refresh2:
			LoadFilters(_filters, 45);
			LoadFilters(_dryFilters, 44);
			_mode = _nextMode = Mode::Normal2;
			break;
		case Mode::Normal1:
		case Mode::Normal2: UpdateSample(); break;
	}
	left = _output[0];
	right = _output[1];
}

void QSound::Serialize(Serializer& s)
{
	for(int i = 0; i < 16; i++) {
		SVI(_voices[i].Bank);
		SVI(_voices[i].Address);
		SVI(_voices[i].Phase);
		SVI(_voices[i].Rate);
		SVI(_voices[i].LoopLength);
		SVI(_voices[i].EndAddress);
		SVI(_voices[i].Volume);
		SVI(_voices[i].Echo);
	}
	for(int i = 0; i < 3; i++) {
		SVI(_adpcm[i].StartAddress);
		SVI(_adpcm[i].EndAddress);
		SVI(_adpcm[i].Bank);
		SVI(_adpcm[i].Volume);
		SVI(_adpcm[i].Start);
		SVI(_adpcm[i].CurrentVolume);
		SVI(_adpcm[i].StepSize);
		SVI(_adpcm[i].CurrentAddress);
	}
	SVArray(_pan, 19);
	SVArray(_voiceOutput, 19);
	SV(_echo.EndPosition);
	SV(_echo.Feedback);
	SV(_echo.Length);
	SV(_echo.LastSample);
	SV(_echo.Position);
	SVArray(_echo.Data, EchoSize);
	for(int i = 0; i < 2; i++) {
		for(Filter* filter : { &_filters[i], &_dryFilters[i] }) {
			string name = filter == &_filters[i] ? "filter" : "dryFilter";
			s.Stream(filter->TapCount, (name + ".tapCount").c_str(), i);
			s.Stream(filter->Position, (name + ".position").c_str(), i);
			s.Stream(filter->Table, (name + ".table").c_str(), i);
			s.StreamArray(filter->Taps, FilterSize, (name + std::to_string(i) + ".taps").c_str());
			s.StreamArray(filter->Delay, FilterSize, (name + std::to_string(i) + ".delay").c_str());
		}
		for(DelayLine* line : { &_wet[i], &_dry[i] }) {
			string name = line == &_wet[i] ? "wet" : "dry";
			s.Stream(line->Delay, (name + ".delay").c_str(), i);
			s.Stream(line->Volume, (name + ".volume").c_str(), i);
			s.Stream(line->WritePosition, (name + ".writePosition").c_str(), i);
			s.Stream(line->ReadPosition, (name + ".readPosition").c_str(), i);
			s.StreamArray(line->Data, DelaySize, (name + std::to_string(i) + ".data").c_str());
		}
	}
	SV(_dataLatch);
	SV(_mode);
	SV(_nextMode);
	SV(_updateDelays);
	SV(_counter);
	SV(_ready);
	SVArray(_output, 2);
}
