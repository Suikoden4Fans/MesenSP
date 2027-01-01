#pragma once
#include "pch.h"
#include "MD/MdTypes.h"
#include "SMS/SmsTypes.h"
#include "Shared/BaseState.h"

//State of the picture's chips
struct ArcadeVideoState : public BaseState
{
	uint32_t FrameCount;
	uint16_t Scanline;
	uint16_t Cycle;

	uint16_t RegistersA[0x20]; //CPS-A
	uint16_t RegistersB[0x20]; //CPS-B
};

struct ArcadeState : public BaseState
{
	MdM68kState Cpu;
	SmsCpuState SoundCpu;
	ArcadeVideoState Video;
};
