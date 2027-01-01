#pragma once
#include "pch.h"
#include "Arcade/Sound/ArcadeSoundChip.h"
#include "Arcade/Sound/Okim6295.h"
#include "Utilities/Audio/ymfm/ymfm_opm.h"

class ArcadeZ80;
class Emulator;

//Sound of most CPS1 boards: a YM2151 for the music (same clock as the Z80) and an OKI MSM6295 for the voices (1 MHz)
class Cps1SoundChips final : public ArcadeSoundChip, public ymfm::ymfm_interface
{
private:
	static constexpr uint32_t ClocksPerSample = 64;
	static constexpr uint32_t ClockRate = 3579545;
	static constexpr uint32_t SampleRate = ClockRate / ClocksPerSample;
	static constexpr uint32_t OkiClockRate = 1000000;

	Emulator* _emu = nullptr;
	ArcadeZ80* _cpu = nullptr;
	ymfm::ym2151 _ym;
	Okim6295 _oki;

	uint64_t _clock = 0; //Start of the next sample
	uint64_t _now = 0; //Time of the current access (for the timers)
	uint64_t _timerClock[2] = { UINT64_MAX, UINT64_MAX };
	uint64_t _busyClock = 0;

	uint64_t _okiPosition = 0;
	int32_t _okiOutput = 0;
	int32_t _okiPrevOutput = 0;

	vector<int16_t> _samples;
	std::function<void(int32_t ymLeft, int32_t ymRight, int32_t oki)> _observer;

	void RunTimers(uint64_t clock);
	void GenerateSample();
	void UpdateNextEventClock() { _nextEventClock = std::min(_timerClock[0], _timerClock[1]); }

public:
	Cps1SoundChips(Emulator* emu, ArcadeZ80* cpu, vector<uint8_t>& samples);

	void Run(uint64_t clock) override;
	void PlayQueuedAudio() override;

	uint8_t ReadYm(uint8_t port, uint64_t clock);
	void WriteYm(uint8_t port, uint8_t value, uint64_t clock);
	uint8_t ReadOki(uint64_t clock);
	void WriteOki(uint8_t value, uint64_t clock);
	void SetOkiHighRate(bool enabled, uint64_t clock);

	//Called for each sample, with the output of each chip (for the tests)
	void SetObserver(std::function<void(int32_t, int32_t, int32_t)> observer) { _observer = observer; }

	//ymfm_interface
	void ymfm_set_timer(uint32_t tnum, int32_t durationInClocks) override;
	void ymfm_set_busy_end(uint32_t clocks) override;
	bool ymfm_is_busy() override;
	void ymfm_update_irq(bool asserted) override;

	void Serialize(Serializer& s) override;
};
