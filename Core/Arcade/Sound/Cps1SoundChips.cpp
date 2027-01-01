#include "pch.h"
#include "Arcade/Sound/Cps1SoundChips.h"
#include "Arcade/ArcadeZ80.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

Cps1SoundChips::Cps1SoundChips(Emulator* emu, ArcadeZ80* cpu, vector<uint8_t>& samples) : _ym(*this), _oki(samples)
{
	_emu = emu;
	_cpu = cpu;
	_ym.reset();
	_samples.reserve(4096);
}

void Cps1SoundChips::ymfm_set_timer(uint32_t tnum, int32_t durationInClocks)
{
	if(tnum < 2) {
		_timerClock[tnum] = durationInClocks < 0 ? UINT64_MAX : (_now + durationInClocks);
		UpdateNextEventClock();
	}
}

void Cps1SoundChips::ymfm_set_busy_end(uint32_t clocks)
{
	_busyClock = _now + clocks;
}

bool Cps1SoundChips::ymfm_is_busy()
{
	return _now < _busyClock;
}

void Cps1SoundChips::ymfm_update_irq(bool asserted)
{
	_cpu->SetIrq(asserted);
}

void Cps1SoundChips::RunTimers(uint64_t clock)
{
	while(_nextEventClock <= clock) {
		int timer = _timerClock[1] < _timerClock[0] ? 1 : 0;
		_now = _timerClock[timer];
		_timerClock[timer] = UINT64_MAX;
		UpdateNextEventClock();

		//Sets the flag of the timer, and starts it again (with ymfm_set_timer)
		m_engine->engine_timer_expired(timer);
	}
}

void Cps1SoundChips::GenerateSample()
{
	ymfm::ym2151::output_data output;
	_ym.generate(&output, 1);

	_okiPosition += (uint64_t)ClocksPerSample * OkiClockRate;
	uint64_t length = (uint64_t)_oki.GetClocksPerSample() * ClockRate;
	while(_okiPosition >= length) {
		_okiPosition -= length;
		_okiPrevOutput = _okiOutput;
		_okiOutput = _oki.GenerateSample();
	}

	//The voices have a low rate (7.6 KHz): go from one sample to the next one in small steps
	int32_t oki = _okiPrevOutput + (int32_t)((_okiOutput - _okiPrevOutput) * (int64_t)(_okiPosition / 4096) / (int64_t)(length / 4096));
	if(_observer) {
		_observer(output.data[0], output.data[1], _okiOutput);
	}

	//Same levels as MAME: 0.35 for the music, and 0.3 for the voices. The boards are mono.
	ArcadeConfig& config = _emu->GetSettings()->GetArcadeConfig();
	int32_t mix = (output.data[0] + output.data[1]) * 7 / 20 * (int32_t)config.MusicVolume / 100 + oki * 3 / 10 * (int32_t)config.SampleVolume / 100;
	int16_t sample = (int16_t)std::clamp(mix, -32768, 32767);
	_samples.push_back(sample);
	_samples.push_back(sample);
}

void Cps1SoundChips::Run(uint64_t clock)
{
	while(_clock + ClocksPerSample <= clock) {
		if(_nextEventClock <= _clock) {
			RunTimers(_clock);
		}
		GenerateSample();
		_clock += ClocksPerSample;
	}
	RunTimers(clock);
}

uint8_t Cps1SoundChips::ReadYm(uint8_t port, uint64_t clock)
{
	Run(clock);
	_now = clock;
	return _ym.read(port);
}

void Cps1SoundChips::WriteYm(uint8_t port, uint8_t value, uint64_t clock)
{
	Run(clock);
	_now = clock;
	_ym.write(port, value);
}

uint8_t Cps1SoundChips::ReadOki(uint64_t clock)
{
	Run(clock);
	return _oki.Read();
}

void Cps1SoundChips::WriteOki(uint8_t value, uint64_t clock)
{
	Run(clock);
	_oki.Write(value);
}

void Cps1SoundChips::SetOkiHighRate(bool enabled, uint64_t clock)
{
	Run(clock);
	_oki.SetHighRate(enabled);
}

void Cps1SoundChips::PlayQueuedAudio()
{
	_emu->GetSoundMixer()->PlayAudioBuffer(_samples.data(), (uint32_t)_samples.size() / 2, SampleRate);
	_samples.clear();
}

void Cps1SoundChips::Serialize(Serializer& s)
{
	SV(_oki);
	SV(_clock);
	SV(_now);
	SVArray(_timerClock, 2);
	SV(_busyClock);
	SV(_okiPosition);
	SV(_okiOutput);
	SV(_okiPrevOutput);

	//ymfm saves its state as bytes
	vector<uint8_t> ymState;
	if(s.IsSaving()) {
		ymfm::ymfm_saved_state state(ymState, true);
		_ym.save_restore(state);
	}
	SVVector(ymState);
	if(!s.IsSaving()) {
		ymfm::ymfm_saved_state state(ymState, false);
		_ym.save_restore(state);
		_ym.invalidate_caches();
		UpdateNextEventClock();
		_samples.clear();
	}
}
