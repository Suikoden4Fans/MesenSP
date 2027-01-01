#pragma once
#include "pch.h"
#include "Shared/BaseState.h"

//Next instruction of a processor, with an address of the debugger (see DebugUtilities::GetN64Position)
struct N64Instruction
{
	uint32_t Address;
	uint32_t OpCode;
};

struct N64CpuState : public BaseState
{
	uint64_t CycleCount;

	uint64_t R[32];
	uint64_t HI;
	uint64_t LO;
	uint64_t PC;

	//Coprocessor 0: see N64Registers
	uint64_t Cop0[32];

	//Coprocessor 1 (calculations with fractions)
	uint64_t F[32];
	uint32_t FpuControl;

	bool LoadLinked;
	bool IsDelaySlot; //The next instruction is in the delay slot of a jump
};

struct N64RspState : public BaseState
{
	uint64_t CycleCount;

	uint32_t R[32];
	uint32_t PC;

	uint16_t V[32][8];
	uint16_t Accumulator[3][8]; //Upper, middle and lower part
	uint16_t VCO;
	uint16_t VCC;
	uint8_t VCE;

	uint32_t Status;
	uint32_t DmaMemoryAddress;
	uint32_t DmaRamAddress;

	bool IsDelaySlot;
	bool Halted;
};

struct N64PpuState : public BaseState
{
	uint32_t FrameCount;
	uint32_t Scanline;
	uint32_t Cycle;
};

struct N64State
{
	N64CpuState Cpu;
	N64RspState Rsp;
	N64PpuState Ppu;
};
