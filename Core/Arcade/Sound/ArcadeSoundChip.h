#pragma once
#include "pch.h"
#include "Utilities/ISerializable.h"

//The sound chips of a board. The time is counted in cycles of the sound processor.
class ArcadeSoundChip : public ISerializable
{
public:
	virtual ~ArcadeSoundChip() {}

	//Makes the sound until this time, and the interrupts of the timers
	virtual void Run(uint64_t clock) = 0;

	//The processor must not run over this time without calling Run
	uint64_t GetNextEventClock() { return _nextEventClock; }

	//Called at the end of each picture
	virtual void PlayQueuedAudio() = 0;

protected:
	uint64_t _nextEventClock = UINT64_MAX;
};
