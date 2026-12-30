#include "DreamcastSpeed.h"
#include "hw/sh4/dyna/blockmanager.h"
#include "hw/sh4/sh4_mem.h"

int DreamcastSpeed::_timeslice = SH4_TIMESLICE;
int DreamcastSpeed::_waitScale = 1 << DreamcastSpeed::WaitScaleShift;

void DreamcastSpeed::SetProcessorSpeed(int percent)
{
	_timeslice = SH4_TIMESLICE * percent / 100;
	_waitScale = (1 << WaitScaleShift) * percent / 100;
}

//Returns true for the small loops that only read the same addresses again until a value changes (the next frame, the end of a
//transfer...), or that only count. With a faster processor, they need as many cycles more: they run as often as on the real console.
//The PC would only be busy with them otherwise, and the loops that count give a slow chip the time that it needs.
bool DreamcastSpeed::IsWaitingLoop(const RuntimeBlockInfo& block)
{
	constexpr u32 maxSize = 32;
	bool isLoop = block.BranchBlock == block.vaddr && (block.BlockType == BET_Cond_0 || block.BlockType == BET_Cond_1 || block.BlockType == BET_StaticJump);
	if(!isLoop || block.sh4_code_size > maxSize) {
		return false;
	}

	bool readsMemory = false;
	bool usesValues = false;
	uint32_t addressRegisters = 0; //They contain an address that is read
	uint32_t changedRegisters = 0; //(Not those that always get the same constant)

	auto read = [&](uint32_t addressRegister, uint32_t valueRegister) {
		readsMemory = true;
		addressRegisters |= addressRegister;
		changedRegisters |= valueRegister;
	};
	auto change = [&](uint32_t valueRegister) {
		usesValues = true;
		changedRegisters |= valueRegister;
	};

	for(u32 pc = block.vaddr; pc < block.vaddr + block.sh4_code_size; pc += 2) {
		u16 op = IReadMem16(pc);
		uint32_t n = 1 << ((op >> 8) & 0x0F);
		uint32_t m = 1 << ((op >> 4) & 0x0F);
		constexpr uint32_t r0 = 1;
		u16 type = op & 0x0F;

		switch(op >> 12) {
			case 0x0:
				if(op == 0x0009) {
					//NOP
				} else if(type >= 0x0C && type <= 0x0E) {
					read(r0 | m, n); //MOV @(R0,Rm),Rn
				} else {
					return false;
				}
				break;

			case 0x2:
				if(type >= 0x09 && type <= 0x0B) {
					change(n); //AND, XOR, OR
				} else if(type == 0x08 || type == 0x0C) {
					usesValues = true; //TST, CMP/STR
				} else {
					return false;
				}
				break;

			case 0x3:
				if(type == 0x08 || type == 0x0C) {
					change(n); //SUB, ADD
				} else if(type == 0x00 || type == 0x02 || type == 0x03 || type == 0x06 || type == 0x07) {
					usesValues = true; //CMP
				} else {
					return false;
				}
				break;

			case 0x4:
				switch(op & 0xFF) {
					case 0x10: changedRegisters |= n; break; //DT: the only change in the loops that count
					case 0x11:
					case 0x15: usesValues = true; break; //CMP/PZ, CMP/PL
					case 0x00:
					case 0x01:
					case 0x08:
					case 0x09:
					case 0x18:
					case 0x19:
					case 0x20:
					case 0x21:
					case 0x28:
					case 0x29: change(n); break; //SHLL, SHLR...
					default: return false;
				}
				break;

			case 0x5: read(m, n); break; //MOV.L @(disp,Rm),Rn

			case 0x6:
				if(type <= 0x02) {
					read(m, n); //MOV @Rm,Rn
				} else if(type == 0x03 || type == 0x07 || type == 0x08 || type == 0x09 || type >= 0x0B) {
					change(n); //MOV, NOT, SWAP, NEG, EXTU, EXTS
				} else {
					return false;
				}
				break;

			case 0x7: change(n); break; //ADD #imm,Rn

			case 0x8:
				switch((op >> 8) & 0x0F) {
					case 0x04:
					case 0x05: read(m, r0); break; //MOV @(disp,Rm),R0
					case 0x08: usesValues = true; break; //CMP/EQ #imm,R0
					case 0x09:
					case 0x0B:
					case 0x0D:
					case 0x0F: break; //BT, BF, BT/S, BF/S: the end of the loop
					default: return false;
				}
				break;

			case 0x9: //MOV.W @(disp,PC),Rn
			case 0xA: //BRA: the end of the loop
			case 0xD: //MOV.L @(disp,PC),Rn
			case 0xE: //MOV #imm,Rn
				break;

			case 0xC:
				switch((op >> 8) & 0x0F) {
					case 0x04:
					case 0x05:
					case 0x06: read(0, r0); break; //MOV @(disp,GBR),R0
					case 0x07: break; //MOVA
					case 0x08: usesValues = true; break; //TST #imm,R0
					case 0x09:
					case 0x0A:
					case 0x0B: change(r0); break; //AND, XOR, OR #imm,R0
					case 0x0C: read(r0, 0); break; //TST.B #imm,@(R0,GBR)
					default: return false;
				}
				break;

			default: return false; //Writes, functions, floating point numbers...
		}
	}
	return readsMemory ? (addressRegisters & changedRegisters) == 0 : !usesValues;
}
