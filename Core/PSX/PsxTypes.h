#pragma once
#include "pch.h"
#include "Shared/BaseState.h"

struct PsxInstruction
{
	uint32_t Address;
	uint32_t OpCode;
};

struct PsxCpuState : public BaseState
{
	uint64_t CycleCount;

	uint32_t R[32];
	uint32_t HI;
	uint32_t LO;
	uint32_t PC;

	//Coprocessor 0
	uint32_t SR;
	uint32_t CAUSE;
	uint32_t EPC;
	uint32_t BADA;
	uint32_t BPC;
	uint32_t BDA;
	uint32_t TAR;
	uint32_t DCIC;
	uint32_t BDAM;
	uint32_t BPCM;

	//Coprocessor 2 (GTE)
	uint32_t GteData[32];
	uint32_t GteControl[32];

	//Value that the last instruction has read from memory: it goes into its register (0: none) after the next instruction
	uint32_t LoadValue;
	uint8_t LoadRegister;

	bool IsDelaySlot; //The next instruction is in the delay slot of a jump
	bool Halted; //The DMA uses the memory
};

struct PsxPpuState : public BaseState
{
	uint32_t FrameCount;
	uint32_t Scanline;
	uint32_t Cycle;
};

struct PsxState
{
	PsxCpuState Cpu;
	PsxPpuState Ppu;
};
