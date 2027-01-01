#include "pch.h"
#include "Arcade/Sound/QSoundChip.h"
#include "Arcade/ArcadeZ80.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

QSoundChip::QSoundChip(Emulator* emu, ArcadeZ80* cpu, vector<uint8_t>& samples) : _chip(samples)
{
	_emu = emu;
	_cpu = cpu;
	_chip.Reset();
	_nextEventClock = TimerPeriod;
	_samples.reserve(2048);
}

void QSoundChip::Run(uint64_t clock)
{
	while(_nextEventClock <= clock) {
		_nextEventClock += TimerPeriod;
		_cpu->SetIrq(true);
	}

	while((_sampleCount + 1) * SampleLength <= clock * 10) {
		int16_t left, right;
		_chip.GenerateSample(left, right);
		if(_observer) {
			_observer(left, right);
		}
		int32_t volume = _emu->GetSettings()->GetArcadeConfig().QSoundVolume;
		_samples.push_back((int16_t)(left * volume / 100));
		_samples.push_back((int16_t)(right * volume / 100));
		_sampleCount++;
	}
}

uint8_t QSoundChip::Read(uint64_t clock)
{
	Run(clock);
	return _chip.Read();
}

void QSoundChip::Write(uint8_t port, uint8_t value, uint64_t clock)
{
	Run(clock);
	_chip.Write(port, value);
}

void QSoundChip::PlayQueuedAudio()
{
	_emu->GetSoundMixer()->PlayAudioBuffer(_samples.data(), (uint32_t)_samples.size() / 2, QSound::SampleRate);
	_samples.clear();
}

void QSoundChip::Serialize(Serializer& s)
{
	SV(_chip);
	SV(_sampleCount);
	SV(_nextEventClock);
	if(!s.IsSaving()) {
		_samples.clear();
	}
}
