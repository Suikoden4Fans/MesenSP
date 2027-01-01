//The debugger's side of the engine: runs the instructions one after the other, and shows those that the debugger needs to it
#include <n64/n64.hpp>
#include "N64Engine.h"

using namespace ares;
using namespace ares::Nintendo64;

namespace N64Debug
{
	bool isProcessorHooked = false;
	bool isRspHooked = false;
}

static N64Engine::DebugHost host = {};

//A game runs the same instructions again and again: the debugger says which ones it needs each time (see N64InstructionNeeds). The
//others only call it again when the code has changed.
enum class Knowledge : u8
{
	Unknown,
	NotNeeded,
	Needed
};

struct KnownCode
{
	std::vector<u32> OpCodes;
	std::vector<Knowledge> States;
	bool NeedNext = true;
	u32 SkippedCount = 0;

	void Resize(u32 size)
	{
		if(States.size() != size) {
			OpCodes.assign(size, 0);
			States.assign(size, Knowledge::Unknown);
		}
	}

	void Forget() { std::fill(States.begin(), States.end(), Knowledge::Unknown); }

	bool MustShow(u32 index, u32 opCode)
	{
		constexpr u32 maxSkippedCount = 1000; //In a row: the debugger may want to stop
		if(!NeedNext && index < States.size() && States[index] == Knowledge::NotNeeded && OpCodes[index] == opCode && ++SkippedCount < maxSkippedCount) {
			return false;
		}
		SkippedCount = 0;
		return true;
	}

	void SetNeeds(u32 index, u32 opCode, u8 needs)
	{
		NeedNext = (needs & N64InstructionNeeds::SeeNext) != 0;
		if(index < States.size()) {
			States[index] = needs & N64InstructionNeeds::SeeAgain ? Knowledge::Needed : Knowledge::NotNeeded;
			OpCodes[index] = opCode;
		}
	}
};

static KnownCode processorCode;
static KnownCode rspCode;

static bool isShowing = false; //The debugger has the next instruction: it can be stopped
static bool isStateLoaded = false; //By the debugger, at this moment
static bool isShown = false; //The debugger already knows the next instruction
static bool isRspRunning = false;
static u32 instructionAddress = 0; //Of the instruction that runs
static u64 instructionClock = 0; //When it started

//The recompiler's block that the processor is in. The other chips only get their time at its end.
struct CurrentBlock
{
	bool IsActive = false;
	bool IsConditional = false; //The last instruction was a conditional jump
	u32 EndAddress = 0;
};
static CurrentBlock currentBlock;

void N64Engine::SetRunHost(const DebugHost& newHost)
{
	host = newHost;
}

void N64Engine::SetInstructionHooks(bool processor, bool rspProgram)
{
	if(N64Debug::isProcessorHooked != processor) {
		N64Debug::isProcessorHooked = processor;
		processorCode.Resize(processor ? rdram.ram.size / 4 : 0);
		processorCode.NeedNext = true;
		isShown = false;
		currentBlock = {};
	}
	if(N64Debug::isRspHooked != rspProgram) {
		N64Debug::isRspHooked = rspProgram;
		rspCode.Resize(rspProgram ? 0x1000 / 4 : 0);
		rspCode.NeedNext = true;
	}
}

void N64Engine::ForgetInstructions()
{
	processorCode.Forget();
	rspCode.Forget();
}

void N64Engine::NeedInstructions(bool isRsp)
{
	(isRsp ? rspCode : processorCode).NeedNext = true;
}

//---- Processor ----

//The instruction that the processor would read, without any effect on the console
static u32 peekInstruction(const CPU::PhysAccess& access)
{
	if(access.cache) {
		auto& line = cpu.icache.line(access.vaddr);
		if(line.hit(access.paddr)) {
			return line.read(access.paddr);
		}
	}
	if(access.paddr < rdram.ram.size) {
		u32 opCode;
		memcpy(&opCode, rdram.ram.data + (access.paddr & ~3), 4);
		return opCode;
	}
	Thread thread {};
	return bus.read<Word>(access.paddr, thread, RBusDevice::ARES_DEBUGGER);
}

static CPU::PhysAccess getInstructionAccess()
{
	return cpu.devirtualize<Read, Word>(cpu.ipu.pc, false, false);
}

static bool hasInterrupt()
{
	const auto& status = cpu.scc.status;
	return (cpu.scc.cause.interruptPending & status.interruptMask) && status.interruptEnable && !status.exceptionLevel && !status.errorLevel;
}

//An instruction of one of the recompiler's blocks
static void runBlockInstruction(const CPU::PhysAccess& access, bool isFirst)
{
	//Its code only looks at the instruction cache at the start of the block and of each line
	if((isFirst || !(access.vaddr & 0x1f)) && !cpu.icache.line(access.vaddr).hit(access.paddr)) {
		cpu.icacheFillLine(access.vaddr, access.paddr);
	}
	const u32 opCode = peekInstruction(access);
	const u32 jumpToSelf = 2 << 26 | u32(access.vaddr >> 2 & 0x3ff'ffff);
	const bool isWaiting = opCode == 0x1000'ffff || opCode == jumpToSelf;

	cpu.pipeline.begin();
	cpu.decoderEXECUTE(opCode);
	cpu.ipu.r[0].u64 = 0;
	const bool isBlockEnded = cpu.pipeline.state & CPU::Pipeline::EndBlock;
	cpu.pipeline.end();
	cpu.step((isWaiting ? 64 : 1) * 2);

	//The time is only checked after jumps, exceptions and changes of the code that is running, and at the end
	const CPU::OpInfo info = cpu.decoderEXECUTEInfo(opCode);
	const bool isAfterConditional = currentBlock.IsConditional;
	const bool isTimeUp = cpu.Thread::clock >= cpu.jitClockTarget;
	currentBlock.IsConditional = info.branch() && !info.unconditionalJump();
	if(isBlockEnded || access.paddr + 4 == currentBlock.EndAddress || (isAfterConditional && isTimeUp)) {
		currentBlock = {};
		if(isTimeUp) {
			cpu.synchronize();
		}
	}
}

static void runInstruction()
{
	//(Like the recompiler: interrupts are only possible between 2 blocks)
	if(!currentBlock.IsActive && (hasInterrupt() || cpu.scc.nmiPending || cpu.scc.sysadFrozen)) {
		isShown = false;
		cpu.instruction();
		cpu.synchronize();
		return;
	}

	instructionClock = cpu.totalClocks + cpu.Thread::clock;
	CPU::PhysAccess access = getInstructionAccess();
	if(access && !isShown) {
		const u32 opCode = peekInstruction(access);
		const u32 index = access.paddr >> 2;
		instructionAddress = access.paddr;
		if(processorCode.MustShow(index, opCode)) {
			isShowing = true;
			const u8 needs = host.ProcessInstruction(host.Context, access.paddr, opCode);
			isShowing = false;
			processorCode.SetNeeds(index, opCode, needs);
			if(isStateLoaded) {
				//The debugger is at the instruction of this state now
				isStateLoaded = false;
				processorCode.NeedNext = true;
				return;
			}
			//The debugger may also have changed the program counter
			access = getInstructionAccess();
			instructionAddress = access.paddr;
		}
	}
	isShown = false;

	//The other chips must get their time at the same places as without the debugger: some programs wait for a line of the picture, and only
	//see it if they look at the right moment. The recompiler is asked for its block (this makes the code, but doesn't run it), and the
	//instructions of the block run here.
	const bool isFirst = !currentBlock.IsActive;
	if(isFirst && access && access.cache && !(access.vaddr & 3)) {
		if(auto block = cpu.recompiler.block(cpu.ipu.pc, access.paddr)) {
			cpu.updateClockTarget();
			cpu.recompiler.activeBlock = block;
			currentBlock = { true, false, block->endAddress };
		}
	}
	if(currentBlock.IsActive && access) {
		runBlockInstruction(access, isFirst);
	} else {
		//Programs that don't use the cache
		currentBlock = {};
		cpu.instruction();
		cpu.synchronize();
	}
}

void N64Debug::RunProcessor()
{
	while(isProcessorHooked && !vi.refreshed) {
		runInstruction();
	}
}

void N64Debug::ProcessException(bool isInterrupt)
{
	//(In the delay slot of a jump, this is the address of the jump: it will run again)
	host.ProcessInterrupt(host.Context, N64Engine::GetPhysicalAddress(cpu.scc.epc), N64Engine::GetPhysicalAddress(cpu.ipu.pc), isInterrupt);
}

//---- RSP ----

static u32 readDmem(u32 address, u32 size)
{
	u32 value = 0;
	for(u32 i = 0; i < size; i++) {
		value = (value << 8) | ((u8*)rsp.dmem.data)[(address + i) & 0xfff];
	}
	return value;
}

//The part of the data memory that an instruction of the RSP reads or writes
struct RspAccess
{
	u32 Address = 0;
	u32 Count = 0; //Bytes
	bool IsWrite = false;

	//Some vector instructions use one byte out of 2 or 4, and go on at the start of 16 bytes after their end
	u32 Step = 1;
	u32 Base = 0;
	bool IsWrapped = false;

	//In parts of 1, 2 or 4 bytes
	template<typename F>
	void ForEach(F process) const
	{
		if(Step > 1 || IsWrapped) {
			for(u32 i = 0; i < Count; i++) {
				process((Base + ((Address + i * Step) & 15)) & 0xfff, 1);
			}
			return;
		}
		u32 address = Address;
		u32 size = Count;
		while(size > 0) {
			const u32 length = !(address & 3) && size >= 4 ? 4 : (!(address & 1) && size >= 2 ? 2 : 1);
			process(address & 0xfff, length);
			address += length;
			size -= length;
		}
	}
};

static RspAccess getRspAccess(u32 instruction)
{
	const u32 code = instruction >> 26;
	const u32 base = rsp.ipu.r[(instruction >> 21) & 31].u32;
	RspAccess access;
	switch(code) {
		case 0x20:
		case 0x24:
		case 0x28: access.Count = 1; break; //LB, LBU, SB
		case 0x21:
		case 0x25:
		case 0x29: access.Count = 2; break; //LH, LHU, SH
		case 0x23:
		case 0x27:
		case 0x2b: access.Count = 4; break; //LW, LWU, SW
	}
	if(access.Count > 0) {
		access.Address = base + (s16)instruction;
		access.IsWrite = code >= 0x28;
		return access;
	}
	if(code != 0x32 && code != 0x3a) {
		return access;
	}

	//Vectors. The loads only read the bytes that still have a place in the vector after the element.
	static constexpr u8 scales[] = { 1, 2, 4, 8, 16, 16, 8, 8, 16, 16, 16, 16 };
	const u32 type = (instruction >> 11) & 31;
	if(type >= std::size(scales)) {
		return access;
	}
	const bool isWrite = code == 0x3a;
	const u32 address = base + ((s32)(instruction << 25) >> 25) * scales[type];
	const u32 element = isWrite ? 0 : (instruction >> 7) & 15;
	access.IsWrite = isWrite;
	access.Address = address;
	switch(type) {
		case 0:
		case 1:
		case 2:
		case 3: access.Count = std::min<u32>(1 << type, 16 - element); break; //LBV, LSV, LLV, LDV
		case 4: access.Count = 16 - std::max(address & 15, element); break; //LQV: up to the end of the 16 bytes
		case 5: //LRV: from their start
			access.Address = address & ~15;
			access.Count = (address & 15) > element ? (address & 15) - element : 0;
			break;

		case 6:
		case 7: //LPV, LUV
			access.Count = 8;
			access.IsWrapped = !isWrite;
			break;

		case 8: //LHV
			access.Count = 8;
			access.Step = 2;
			break;

		case 9: //LFV
			access.Count = 4;
			access.Step = 4;
			break;

		default: //LTV, SWV
			access.Address = address & ~7;
			access.Count = type == 10 && !isWrite ? 0 : 16;
			break;
	}
	if(access.Step > 1 || access.IsWrapped) {
		access.Base = address & ~7;
		access.Address = (address & 7) - element;
	}
	return access;
}

static void executeRsp()
{
	RspAccess access;
	if(N64Engine::HasRspAccessHooks()) {
		access = getRspAccess(rsp.pipeline.instruction);
	}
	if(!access.IsWrite) {
		access.ForEach([](u32 address, u32 length) { host.ProcessRspRead(host.Context, address, readDmem(address, length), (u8)length, false); });
	}
	rsp.interpreterEXECUTE();
	if(access.IsWrite) {
		access.ForEach([](u32 address, u32 length) { host.ProcessRspWrite(host.Context, address, readDmem(address, length), (u8)length, false); });
	}
}

static void showRspInstruction()
{
	const u32 opCode = rsp.imem.read<Word>(rsp.ipu.pc);
	const u32 index = (rsp.ipu.pc & 0xfff) >> 2;
	if(rspCode.MustShow(index, opCode)) {
		rspCode.SetNeeds(index, opCode, host.ProcessRspInstruction(host.Context, 0x1000 | (rsp.ipu.pc & 0xfff), opCode));
	}
}

//Does the same as RSP::instruction with the interpreter: 2 instructions can run at the same time
static void runRspInstruction()
{
	showRspInstruction();

	rsp.pipeline.dblIssueCount = 0;
	const u32 instruction = rsp.imem.read<Word>(rsp.ipu.pc);
	rsp.instructionPrologue(instruction);
	rsp.branch.begin();
	rsp.pipeline.begin();
	const RSP::OpInfo op0 = rsp.decoderEXECUTE(instruction);
	rsp.pipeline.issue(op0);
	executeRsp();

	if(!rsp.pipeline.singleIssue && !op0.branch() && RSP::canDualIssue(op0, rsp.decoderEXECUTE(rsp.imem.read<Word>(rsp.ipu.pc + 4)))) {
		rsp.pipeline.dblIssueCount = 1;
		rsp.ipu.r[0].u32 = 0;
		rsp.instructionBranchEpilogue();

		const u32 address = rsp.ipu.pc;
		showRspInstruction();
		if(rsp.ipu.pc == address) {
			const u32 second = rsp.imem.read<Word>(rsp.ipu.pc);
			rsp.instructionPrologue(second);
			rsp.branch.begin();
			rsp.pipeline.issue(rsp.decoderEXECUTE(second));
			executeRsp();
		}
	}

	rsp.pipeline.end();
	rsp.ipu.r[0].u32 = 0;
	rsp.instructionBranchEpilogue();

	rsp.step(rsp.pipeline.clocks);
	rsp.profile.cycles += rsp.pipeline.clocks;
	rsp.pipeline.clocksTotal += rsp.pipeline.clocks;
}

void N64Debug::RunRsp()
{
	isRspRunning = true;
	while(rsp.Thread::clock < 0) {
		const s64 clock = rsp.Thread::clock;
		if(rsp.status.halted) {
			rsp.step(128);
			rsp.profile.cycles += 128;
			rsp.profile.haltedCycles += 128;
		} else {
			runRspInstruction();
		}
		rsp.dmaStep(rsp.Thread::clock - clock);
	}
	isRspRunning = false;
}

//---- Registers ----

uint64_t N64Engine::GetClock()
{
	//(The processor has already run when it is the RSP's turn: its clock is the time that is still missing)
	return cpu.totalClocks + (isRspRunning ? rsp.Thread::clock : cpu.Thread::clock);
}

void N64Engine::SetStateLoaded(bool isInstructionShown)
{
	isStateLoaded = isShowing;
	isShown = isInstructionShown;
}

bool N64Engine::IsInstructionShown()
{
	return isShowing || isShown;
}

bool N64Engine::IsStateLoaded()
{
	return isStateLoaded;
}

void N64Engine::GetCurrentBlock(bool& isActive, bool& isConditional, uint32_t& endAddress)
{
	isActive = currentBlock.IsActive;
	isConditional = currentBlock.IsConditional;
	endAddress = currentBlock.EndAddress;
}

void N64Engine::SetCurrentBlock(bool isActive, bool isConditional, uint32_t endAddress)
{
	currentBlock = { isActive, isConditional, endAddress };
}

uint64_t N64Engine::GetInstructionClock()
{
	return instructionClock;
}

uint32_t N64Engine::GetInstructionAddress()
{
	return instructionAddress;
}

uint32_t N64Engine::GetProgramCounter()
{
	return GetPhysicalAddress(cpu.ipu.pc);
}

uint32_t N64Engine::GetPhysicalAddress(uint64_t address)
{
	const CPU::PhysAccess access = cpu.devirtualize<Read, Word>(address & ~3ull, false, false);
	return access ? access.paddr | (u32)(address & 3) : 0xffffffff;
}

//Address that the processor uses for a physical one: like the program that runs now, if it uses virtual memory
static u64 getVirtualAddress(u32 address)
{
	const u64 pc = cpu.ipu.pc;
	const bool isMapped = (s64)pc >= 0 || (u32)pc >= 0xc0000000;
	if(isMapped) {
		for(const auto& entry : cpu.tlb.entry) {
			const u64 pageSize = ((entry.pageMask | 0x1fff) + 1) / 2;
			for(u32 i = 0; i < 2; i++) {
				const u64 start = entry.physicalAddress[i] & ~(pageSize - 1);
				if(entry.valid[i] && address >= start && address < start + pageSize) {
					const u64 result = (entry.virtualAddress & ~(pageSize * 2 - 1)) + i * pageSize + (address - start);
					const u64 extended = (u64)(s64)(s32)(u32)result;
					if(N64Engine::GetPhysicalAddress(extended) == address) {
						return extended;
					}
				}
			}
		}
	}
	return address < rdram.ram.size ? 0xffffffff80000000ull | address : 0xffffffffa0000000ull | address;
}

//Registers of the coprocessor for fractions. With 16 registers of 64 bits (FR is 0), the odd ones are the upper halves of the even ones.
static auto isUpperHalf(u32 index) -> bool
{
	return !cpu.scc.status.floatingPointMode && (index & 1);
}

static auto getFpuRegister(u32 index) -> u64
{
	return isUpperHalf(index) ? cpu.fpu.r[index - 1].u32h : cpu.fpu.r[index].u64;
}

N64Registers N64Engine::GetRegisters()
{
	N64Registers regs;
	//(Register 1 is a random number: it must stay the next one for the program)
	const Random generator = ares::Nintendo64::random;
	for(u32 i : range(32)) {
		regs.R[i] = cpu.ipu.r[i].u64;
		regs.F[i] = getFpuRegister(i);
		regs.Cop0[i] = cpu.getControlRegister(i);
	}
	ares::Nintendo64::random = generator;
	regs.HI = cpu.ipu.hi.u64;
	regs.LO = cpu.ipu.lo.u64;
	regs.PC = cpu.ipu.pc;
	regs.NextPC = cpu.pipeline.nextpc;
	regs.IsDelaySlot = cpu.pipeline.inDelaySlot();
	regs.FpuControl = (u32)cpu.getControlRegisterFPU(31);
	regs.LoadLinked = cpu.scc.llbit;
	const CPU::PhysAccess access = getInstructionAccess();
	regs.PhysicalPC = access ? access.paddr : 0xffffffff;
	regs.OpCode = access ? peekInstruction(access) : 0;
	return regs;
}

void N64Engine::SetRegisters(const N64Registers& regs)
{
	for(u32 i : range(1, 32)) {
		cpu.ipu.r[i].u64 = regs.R[i];
	}

	//(Before the status register, which has the number of registers. Only the changed ones: a half can be in 2 of them.)
	bool isChanged[32];
	for(u32 i : range(32)) {
		isChanged[i] = regs.F[i] != getFpuRegister(i);
	}
	for(u32 i : range(32)) {
		if(isChanged[i] && isUpperHalf(i)) {
			cpu.fpu.r[i - 1].u32h = regs.F[i];
		} else if(isChanged[i]) {
			cpu.fpu.r[i].u64 = regs.F[i];
		}
	}

	for(u32 i : range(32)) {
		//(Count: only when it was changed, it goes on all the time. Not the random number, and those that can only be read.)
		if(i != 1 && i != 8 && i != 15 && i != 27 && regs.Cop0[i] != cpu.getControlRegister(i)) {
			cpu.setControlRegister(i, regs.Cop0[i]);
		}
	}
	cpu.ipu.hi.u64 = regs.HI;
	cpu.ipu.lo.u64 = regs.LO;
	if(regs.FpuControl != (u32)cpu.getControlRegisterFPU(31)) {
		cpu.setControlRegisterFPU(31, regs.FpuControl);
	}
}

uint64_t N64Engine::GetRegister(int id)
{
	return cpu.ipu.r[id & 31].u64;
}

void N64Engine::SetProgramCounter(uint32_t address)
{
	currentBlock = {};
	cpu.pipeline.setPc(getVirtualAddress(address));
}

N64RspRegisters N64Engine::GetRspRegisters()
{
	N64RspRegisters regs;
	for(u32 i : range(32)) {
		regs.R[i] = rsp.ipu.r[i].u32;
		for(u32 n : range(8)) {
			regs.V[i][n] = rsp.vpu.r[i].element(n);
		}
	}
	for(u32 n : range(8)) {
		regs.Accumulator[0][n] = rsp.vpu.acch.element(n);
		regs.Accumulator[1][n] = rsp.vpu.accm.element(n);
		regs.Accumulator[2][n] = rsp.vpu.accl.element(n);
		//(Element 0 is bit 0)
		regs.VCO |= (rsp.vpu.vcol.element(n) ? 1 << n : 0) | (rsp.vpu.vcoh.element(n) ? 0x100 << n : 0);
		regs.VCC |= (rsp.vpu.vccl.element(n) ? 1 << n : 0) | (rsp.vpu.vcch.element(n) ? 0x100 << n : 0);
		regs.VCE |= rsp.vpu.vce.element(n) ? 1 << n : 0;
	}
	regs.PC = 0x1000 | (rsp.ipu.pc & 0xfff);
	regs.OpCode = rsp.imem.read<Word>(rsp.ipu.pc);
	regs.IsDelaySlot = rsp.branch.inDelaySlot();
	regs.Halted = rsp.status.halted;

	//(Like RSP::ioRead, which also changes the time when the RSP runs)
	const auto& status = rsp.status;
	u32 flags[] = { status.halted, status.broken, rsp.dma.busy.any(), rsp.dma.full.any(), status.full, status.singleStep, status.interruptOnBreak };
	for(u32 i : range(7)) {
		regs.Status |= flags[i] << i;
	}
	for(u32 i : range(8)) {
		regs.Status |= (u32)status.signal[i] << (7 + i);
	}
	regs.DmaMemoryAddress = (u32)rsp.dma.current.pbusAddress | (rsp.dma.current.pbusRegion ? 0x1000 : 0);
	regs.DmaRamAddress = (u32)rsp.dma.current.dramAddress;
	return regs;
}

void N64Engine::SetRspRegisters(const N64RspRegisters& regs)
{
	for(u32 i : range(1, 32)) {
		rsp.ipu.r[i].u32 = regs.R[i];
	}
	for(u32 i : range(32)) {
		for(u32 n : range(8)) {
			rsp.vpu.r[i].element(n) = regs.V[i][n];
		}
	}
	for(u32 n : range(8)) {
		rsp.vpu.acch.element(n) = regs.Accumulator[0][n];
		rsp.vpu.accm.element(n) = regs.Accumulator[1][n];
		rsp.vpu.accl.element(n) = regs.Accumulator[2][n];
		rsp.vpu.vcol.element(n) = regs.VCO & (1 << n) ? 0xffff : 0;
		rsp.vpu.vcoh.element(n) = regs.VCO & (0x100 << n) ? 0xffff : 0;
		rsp.vpu.vccl.element(n) = regs.VCC & (1 << n) ? 0xffff : 0;
		rsp.vpu.vcch.element(n) = regs.VCC & (0x100 << n) ? 0xffff : 0;
		rsp.vpu.vce.element(n) = regs.VCE & (1 << n) ? 0xffff : 0;
	}
}

uint32_t N64Engine::GetRspRegister(int id)
{
	return rsp.ipu.r[id & 31].u32;
}

uint32_t N64Engine::GetRspProgramCounter()
{
	return 0x1000 | (rsp.ipu.pc & 0xfff);
}

bool N64Engine::IsRspHalted()
{
	return rsp.status.halted;
}

void N64Engine::SetRspProgramCounter(uint32_t address)
{
	rsp.branch.setPc(address & 0xffc);
	rsp.ipu.pc = address & 0xffc;
}
