#pragma once
#include "pch.h"
#include "Arcade/Sound/ArcadeSoundChip.h"
#include "Arcade/Sound/QSound.h"

class ArcadeZ80;
class Emulator;

//Sound of the boards with the QSound chip: the chip, and a timer for the Z80 (8 MHz): 250 interrupts per second
class QSoundChip final : public ArcadeSoundChip
{
private:
	static constexpr uint32_t ClockRate = 8000000;
	static constexpr uint32_t TimerPeriod = 32000;

	//Length of a sample, in tenths of a cycle
	static constexpr uint32_t SampleLength = (uint32_t)((uint64_t)ClockRate * QSound::ClocksPerSample * 10 / QSound::ClockRate);

	Emulator* _emu = nullptr;
	ArcadeZ80* _cpu = nullptr;
	QSound _chip;

	uint64_t _sampleCount = 0;
	vector<int16_t> _samples;
	std::function<void(int32_t left, int32_t right)> _observer;

public:
	QSoundChip(Emulator* emu, ArcadeZ80* cpu, vector<uint8_t>& samples);

	void Run(uint64_t clock) override;
	void PlayQueuedAudio() override;

	uint8_t Read(uint64_t clock);
	void Write(uint8_t port, uint8_t value, uint64_t clock);

	//Called for each sample (for the tests)
	void SetObserver(std::function<void(int32_t, int32_t)> observer) { _observer = observer; }

	void Serialize(Serializer& s) override;
};
