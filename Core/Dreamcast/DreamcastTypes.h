#pragma once
#include "pch.h"
#include "Shared/BaseState.h"

//SH-4, the main processor
struct DreamcastSh4State : public BaseState
{
	uint64_t CycleCount;
	uint32_t R[16];
	uint32_t Bank[8]; //R0 to R7 of the other bank
	uint32_t PC;
	uint32_t PR;
	uint32_t GBR;
	uint32_t VBR;
	uint32_t MACH;
	uint32_t MACL;
	uint32_t SR;
	uint32_t SSR;
	uint32_t SPC;
	uint32_t SGR;
	uint32_t DBR;

	//Floating point: the bits of each value
	uint32_t FR[16];
	uint32_t XF[16];
	uint32_t FPUL;
	uint32_t FPSCR;
};

//ARM7DI, the sound processor
struct DreamcastArm7State : public BaseState
{
	uint64_t CycleCount;
	uint32_t R[16]; //R15: address of the next instruction
	uint32_t CPSR;
	uint32_t SPSR;
	bool Stopped; //Turned off by the game
};

struct DreamcastPpuState : public BaseState
{
	uint32_t FrameCount;
	uint32_t Scanline;
	uint32_t Cycle;
};

struct DreamcastState
{
	DreamcastSh4State Cpu;
	DreamcastArm7State SoundCpu;
	DreamcastPpuState Ppu;
};
