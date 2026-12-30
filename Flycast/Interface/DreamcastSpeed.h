#pragma once
#include "types.h"
#include "hw/sh4/sh4_sched.h"

struct RuntimeBlockInfo;

//A main processor (SH-4) that is faster than the real one, see DreamcastSpeedSettings.
//
//The engine runs the processor for a few cycles (SH4_TIMESLICE), then all the other chips for the same time, and starts again. A faster
//processor runs for more cycles: the other chips, the timers and the frames don't change. The engine calls these functions (see
//patches/mesen.patch).
struct DreamcastSpeed
{
private:
	static int _timeslice;
	static int _waitScale;

public:
	static void SetProcessorSpeed(int percent);

	//Cycles of the processor for each timeslice of the other chips
	static const int& GetTimeslice() { return _timeslice; }

	//Time since the start of the timeslice, for the other chips and the timers. cycleCounter: the cycles that the processor still has to run.
	static int GetTime(int cycleCounter)
	{
		int time = _timeslice - cycleCounter;
		return _timeslice == SH4_TIMESLICE ? time : time * SH4_TIMESLICE / _timeslice;
	}

	//Waiting loops don't become faster: 256 of their cycles count as this number (rounded up: they never wait for a shorter time)
	static constexpr int WaitScaleShift = 8;
	static const int& GetWaitScale() { return _waitScale; }
	static bool IsWaitingLoop(const RuntimeBlockInfo& block);
};
