#include <algorithm>
#include <atomic>
#include <vector>
#include "DreamcastDebug.h"
#include "DreamcastSpeed.h"
#include "debug/gdb_server.h"
#include "hw/arm7/arm7.h"
#include "hw/arm7/arm7_rec.h"
#include "hw/mem/addrspace.h"
#include "hw/sh4/dyna/blockmanager.h"
#include "hw/sh4/dyna/ngen.h"
#include "hw/sh4/modules/ccn.h"
#include "hw/sh4/modules/mmu.h"
#include "hw/sh4/sh4_core.h"
#include "hw/sh4/sh4_interpreter.h"
#include "hw/sh4/sh4_mem.h"
#include "hw/sh4/sh4_opcode_list.h"
#include "oslib/host_context.h"

namespace aica
{
	extern int aica_schid;
}

DreamcastDebug::Position DreamcastDebug::CurrentPosition = DreamcastDebug::Position::None;
bool DreamcastDebug::HasMainHooks = false;
bool DreamcastDebug::HasSoundHooks = false;
bool DreamcastDebug::WatchesMemory = false;

static IDreamcastCoreHost* host = nullptr;
static DreamcastHooks hooks;
static DreamcastHooks nextHooks;
static bool hasNextHooks = false;
static std::atomic<bool> isFrameAborted { false };

//The next instruction of the interpreter is the one after a jump
static bool isDelaySlot = false;

//First instruction of RunInstruction
static uint32_t currentAddress = 0;
static uint16_t currentOpCode = 0;
static bool hasException = false;

//See ProcessStateLoaded: only for the first instruction of the next frame
static bool isInstructionKnown = false;
static bool isNextFrameKnown = false;

//What the debugger must see of an instruction
enum class Selection
{
	None, //The recompiler translates it
	Jump, //A call or a return: only where it goes (this is a lot faster)
	Instruction //The instruction, and the memory that it uses
};
static Selection currentSelection = Selection::None;

//For each 4 KB of the 512 MB of addresses: 1: some bytes are watched when they are read, 2: when they are written
static constexpr uint32_t PageBits = 12;
static std::vector<uint8_t> watchedPages(0x20000000 >> PageBits);

//---- Instructions ----

static bool HasDelaySlot(uint16_t op)
{
	switch(op & 0xF000) {
		case 0xA000: //BRA
		case 0xB000: //BSR
			return true;

		case 0x8000: return (op & 0xFD00) == 0x8D00; //BT/S, BF/S
		case 0x4000: return (op & 0xFF) == 0x0B || (op & 0xFF) == 0x2B; //JSR, JMP
		case 0x0000: return (op & 0xFF) == 0x03 || (op & 0xFF) == 0x23 || op == 0x000B || op == 0x002B; //BSRF, BRAF, RTS, RTE
		default: return false;
	}
}

static bool IsCallOrReturn(uint16_t op)
{
	return (op & 0xF000) == 0xB000 || (op & 0xF0FF) == 0x400B || (op & 0xF0FF) == 0x0003 || op == 0x000B || op == 0x002B;
}

static bool IsPrefetch(uint16_t op)
{
	return (op & 0xF0FF) == 0x0083; //PREF @Rn: writes the store queues to the memory
}

static bool AccessesMemory(uint16_t op)
{
	//(Same list as in the engine's sh4_cycles.cpp)
	switch(OpDesc[op]->ex_type) {
		case 2:
		case 3:
		case 5:
		case 6:
		case 7:
		case 12:
		case 17:
		case 18:
		case 19:
		case 22:
		case 23:
		case 25:
		case 27:
		case 29:
		case 31:
		case 33:
		case 35:
			return true;

		default: return false;
	}
}

//The recompiler has its own code for this instruction. Otherwise, it calls the interpreter's.
static bool IsTranslated(uint16_t op)
{
	return OpDesc[op]->rec_oph != nullptr || OpDesc[op]->decode != 0;
}

//---- Addresses ----

//The address isn't one of those that the processor's MMU changes
static uint32_t GetPhysicalDebugAddress(uint32_t addr)
{
	if(addr >= 0xE0000000) {
		//Registers that are inside the processor
		return addr;
	}
	if((addr & 0x1C000000) == 0x0C000000) {
		//Work RAM (4 copies): the most frequent case
		return addr & 0x0CFFFFFF;
	}
	int64_t result = DreamcastCore::GetRelativeAddress(DreamcastCore::GetAbsoluteAddress(addr));
	return result >= 0 ? (uint32_t)result : addr & 0x1FFFFFFF;
}

//Games made with Windows CE use virtual addresses. Returns false when the game must first add this page to the processor's table: the
//access gives an exception, and the instruction runs again after it.
static bool GetAccessAddress(uint32_t addr, uint32_t& debugAddress)
{
	if(addr < 0xE0000000 && mmu_enabled() && mmu_is_translated(addr, 1)) {
		u32 physicalAddress;
		if(mmu_full_lookup(addr, nullptr, physicalAddress) != MmuError::NONE) {
			debugAddress = GetPhysicalDebugAddress(addr);
			return false;
		}
		addr = DreamcastDebug::GetTranslatedAddress(physicalAddress);
	}
	debugAddress = GetPhysicalDebugAddress(addr);
	return true;
}

uint32_t DreamcastDebug::GetDebugAddress(uint32_t addr)
{
	uint32_t debugAddress;
	GetAccessAddress(addr, debugAddress);
	return debugAddress;
}

static bool ContainsAddress(const std::vector<DreamcastAddressRange>& ranges, uint32_t address, uint32_t size = 1)
{
	for(const DreamcastAddressRange& range : ranges) {
		if(address <= range.End && (uint64_t)address + size > range.Start) {
			return true;
		}
	}
	return false;
}

static bool IsWatched(uint32_t addr, uint32_t size, bool isWrite)
{
	return (
		(watchedPages[(addr & 0x1FFFFFFF) >> PageBits] & (isWrite ? 2 : 1)) != 0 &&
		ContainsAddress(isWrite ? hooks.Writes : hooks.Reads, GetPhysicalDebugAddress(addr), size));
}

static void UpdateWatchedPages()
{
	for(uint32_t i = 0; i < watchedPages.size(); i++) {
		//(The bytes of a page of the second copy of the video memory are in 2 pages of the first one)
		uint32_t address = GetPhysicalDebugAddress(i << PageBits);
		uint32_t registers = 0xE0000000 | (i << PageBits);
		uint32_t size = 2 << PageBits;
		bool isRead = ContainsAddress(hooks.Reads, address, size) || ContainsAddress(hooks.Reads, registers, size);
		bool isWritten = ContainsAddress(hooks.Writes, address, size) || ContainsAddress(hooks.Writes, registers, size);
		watchedPages[i] = (isRead ? 1 : 0) | (isWritten ? 2 : 0);
	}
}

//---- Main processor ----

//Stops the instruction or the block that is running, and goes back to the main loop of the recompiler
[[noreturn]] static void LeaveBlock()
{
	host_context_t context = {};
	sh4Dynarec->handleException(context);
	((void (*)())context.pc)();
	std::abort();
}

static void CheckAbort();

struct MemoryFunctions
{
	ReadMem8Func Read8;
	ReadMem16Func Read16;
	ReadMem32Func Read32;
	ReadMem64Func Read64;
	WriteMem8Func Write8;
	WriteMem16Func Write16;
	WriteMem32Func Write32;
	WriteMem64Func Write64;
};

//The engine's functions, while the interpreter uses those below
static MemoryFunctions engineFunctions;

static void ProcessRead(uint32_t addr, uint32_t& value, uint8_t size)
{
	host->ProcessRead(DreamcastCpuId::Main, DreamcastDebug::GetDebugAddress(addr), value, size);
	CheckAbort();
}

static void ProcessWrite(uint32_t addr, uint32_t& value, uint8_t size)
{
	uint32_t debugAddress;
	if(GetAccessAddress(addr, debugAddress)) {
		host->ProcessWrite(DreamcastCpuId::Main, debugAddress, value, size);
		CheckAbort();
	}
}

template<typename T, T (DYNACALL* MemoryFunctions::*Function)(u32)>
static T DYNACALL ReadMemory(u32 addr)
{
	T data = (engineFunctions.*Function)(addr);
	if constexpr(sizeof(T) == 8) {
		uint32_t low = (uint32_t)data;
		uint32_t high = (uint32_t)(data >> 32);
		ProcessRead(addr, low, 4);
		ProcessRead(addr + 4, high, 4);
		return low | ((u64)high << 32);
	} else {
		uint32_t value = data;
		ProcessRead(addr, value, sizeof(T));
		return (T)value;
	}
}

template<typename T, void (DYNACALL* MemoryFunctions::*Function)(u32, T)>
static void DYNACALL WriteMemory(u32 addr, T data)
{
	if constexpr(sizeof(T) == 8) {
		uint32_t low = (uint32_t)data;
		uint32_t high = (uint32_t)(data >> 32);
		ProcessWrite(addr, low, 4);
		ProcessWrite(addr + 4, high, 4);
		(engineFunctions.*Function)(addr, low | ((u64)high << 32));
	} else {
		uint32_t value = data;
		ProcessWrite(addr, value, sizeof(T));
		(engineFunctions.*Function)(addr, (T)value);
	}
}

static const MemoryFunctions debugFunctions = {
	ReadMemory<u8, &MemoryFunctions::Read8>,
	ReadMemory<u16, &MemoryFunctions::Read16>,
	ReadMemory<u32, &MemoryFunctions::Read32>,
	ReadMemory<u64, &MemoryFunctions::Read64>,
	WriteMemory<u8, &MemoryFunctions::Write8>,
	WriteMemory<u16, &MemoryFunctions::Write16>,
	WriteMemory<u32, &MemoryFunctions::Write32>,
	WriteMemory<u64, &MemoryFunctions::Write64>
};

static void SetMemoryFunctions(const MemoryFunctions& functions)
{
	ReadMem8 = functions.Read8;
	ReadMem16 = functions.Read16;
	ReadMem32 = functions.Read32;
	ReadMem64 = functions.Read64;
	WriteMem8 = functions.Write8;
	WriteMem16 = functions.Write16;
	WriteMem32 = functions.Write32;
	WriteMem64 = functions.Write64;
}

static void SelectDebugFunctions()
{
	//(The engine selects its own functions again when the game turns the MMU on or off)
	if(ReadMem8 != debugFunctions.Read8) {
		engineFunctions = { ReadMem8, ReadMem16, ReadMem32, ReadMem64, WriteMem8, WriteMem16, WriteMem32, WriteMem64 };
		SetMemoryFunctions(debugFunctions);
	}
}

static void SelectEngineFunctions()
{
	if(ReadMem8 == debugFunctions.Read8) {
		SetMemoryFunctions(engineFunctions);
	}
}

static void CheckAbort()
{
	if(isFrameAborted) {
		SelectEngineFunctions();
		Sh4Interpreter::Instance = nullptr;
		DreamcastDebug::CurrentPosition = DreamcastDebug::Position::None;
		Sh4cntx.CpuRunning = 0;
		LeaveBlock();
	}
}

//The store queues write 32 bytes at once, to an address that is in two registers, or in the processor's table
static bool GetStoreQueueTarget(uint32_t addr, uint32_t& target)
{
	if((addr >> 26) != 0x38) {
		return false;
	} else if(mmu_enabled()) {
		return !DreamcastMmu::IsWindowsCe() && DreamcastMmu::TranslateStoreQueue(addr, target) == MmuError::NONE;
	}
	uint32_t area = addr & 0x20 ? CCN_QACR1.Area : CCN_QACR0.Area;
	target = (addr & 0x03FFFFE0) | (area << 26);
	return true;
}

static void ProcessStoreQueue(uint32_t addr)
{
	uint32_t target;
	if(GetStoreQueueTarget(addr, target)) {
		uint32_t* values = (uint32_t*)Sh4cntx.sq_buffer[(addr >> 5) & 1].data;
		for(int i = 0; i < 8; i++) {
			host->ProcessWrite(DreamcastCpuId::Main, GetPhysicalDebugAddress(target + i * 4), values[i], 4);
			CheckAbort();
		}
	}
}

//Otherwise, the engine's interpreter raises the exception when it reads the instruction
static bool CanReadInstruction(uint32_t pc)
{
	u32 physicalAddress;
	return (pc & 1) == 0 && (!mmu_enabled() || mmu_instruction_translation(pc, physicalAddress) == MmuError::NONE);
}

void DreamcastDebug::ProcessInstruction()
{
	uint32_t pc = Sh4cntx.pc;
	bool isKnown = isInstructionKnown || currentSelection == Selection::Jump;
	isInstructionKnown = false;
	if(!CanReadInstruction(pc)) {
		return;
	}

	if(!isKnown) {
		CurrentPosition = isDelaySlot ? Position::DelaySlot : Position::Instruction;
		host->ProcessInstruction(DreamcastCpuId::Main, GetDebugAddress(pc), IReadMem16(pc));
		CheckAbort();
	}
	CurrentPosition = Position::Access;

	//(The debugger can change the address and the memory)
	if(Sh4cntx.pc != pc && !CanReadInstruction(Sh4cntx.pc)) {
		return;
	}
	uint16_t op = IReadMem16(Sh4cntx.pc);
	if(!isDelaySlot) {
		currentAddress = Sh4cntx.pc;
		currentOpCode = op;
		isDelaySlot = true;
	}
	if(IsPrefetch(op) && currentSelection == Selection::Instruction) {
		ProcessStoreQueue(Sh4cntx.r[(op >> 8) & 0x0F]);
	}
}

//Runs the instruction at the program counter (and the one after it, for the jumps that have a delay slot) with the interpreter
static void RunInstruction(Selection selection = Selection::Instruction)
{
	currentSelection = selection;
	isDelaySlot = false;
	currentOpCode = 0;
	hasException = false;
	if(selection == Selection::Instruction) {
		SelectDebugFunctions();
	}
	try {
		Sh4Recompiler::Instance->Step();
	} catch(...) {
		SelectEngineFunctions();
		DreamcastDebug::CurrentPosition = DreamcastDebug::Position::None;
		throw;
	}
	DreamcastDebug::CurrentPosition = DreamcastDebug::Position::None;
	if(IsCallOrReturn(currentOpCode) && !hasException) {
		host->ProcessJump(DreamcastDebug::GetDebugAddress(currentAddress), currentOpCode, DreamcastDebug::GetDebugAddress(Sh4cntx.pc));
	}
}

static Selection GetSelection(uint32_t addr)
{
	uint16_t op = addrspace::read16(addr);
	bool isCallOrReturn = IsCallOrReturn(op);
	bool hasDelaySlot = isCallOrReturn || HasDelaySlot(op);
	if(hasDelaySlot && (addr & 0xFFF) == 0xFFE && mmu_enabled()) {
		//Virtual addresses: the next instruction is in another page, which can be anywhere in the memory
		return Selection::Instruction;
	}
	if(!hooks.Instructions.empty() && ContainsAddress(hooks.Instructions, GetPhysicalDebugAddress(addr), hasDelaySlot ? 4 : 2)) {
		return Selection::Instruction;
	}
	if(DreamcastDebug::WatchesMemory) {
		if(hasDelaySlot) {
			op = addrspace::read16(addr + 2);
		}
		if((AccessesMemory(op) && (isCallOrReturn || !IsTranslated(op))) || (IsPrefetch(op) && !hooks.Writes.empty())) {
			return Selection::Instruction;
		}
	}
	return isCallOrReturn ? Selection::Jump : Selection::None;
}

//Called by the main loop of the recompiler instead of a translated block
static void RunBlock()
{
	if(hooks.Main == DreamcastHookMode::All) {
		do {
			RunInstruction();
			DreamcastDebug::UpdateHooks();
		} while(Sh4cntx.cycle_counter > 0 && Sh4cntx.CpuRunning && hooks.Main == DreamcastHookMode::All);
		SelectEngineFunctions();
		return;
	}

	u32 address = Sh4cntx.pc;
	if(mmu_enabled() && mmu_instruction_translation(Sh4cntx.pc, address) != MmuError::NONE) {
		address = Sh4cntx.pc;
	}
	Selection selection = GetSelection(address);
	if(selection != Selection::None) {
		//(When another thread waits for the debugger, the console stops at this instruction)
		RunInstruction(host->HasBreakRequest() ? Selection::Instruction : selection);
		SelectEngineFunctions();
		DreamcastDebug::UpdateHooks();
	} else {
		//Translate the next instructions, like without the debugger. They run when the main loop looks for them again.
		isInstructionKnown = false;
		rdv_FailedToFindBlock(Sh4cntx.pc);
	}
}

bool DreamcastDebug::EndsBlock(uint32_t blockAddress, uint32_t offset)
{
	if(hooks.Main != DreamcastHookMode::Selected || offset == 0) {
		return false;
	}
	uint32_t addr = blockAddress + offset;
	if(WatchesMemory) {
		//Each instruction that uses the memory is alone in its block (see RunWatchedInstruction)
		uint16_t op = addrspace::read16(addr);
		if(AccessesMemory(op) || AccessesMemory(addrspace::read16(addr - 2)) || (HasDelaySlot(op) && AccessesMemory(addrspace::read16(addr + 2)))) {
			return true;
		}
	}
	return GetSelection(addr) != Selection::None;
}

void DreamcastDebug::ProcessNewBlock(uint32_t addr, uint32_t size)
{
	if(HasMainHooks && host) {
		host->ProcessNewCode(GetPhysicalDebugAddress(addr), size, Sh4cntx.fpscr.full);
	}
}

//A translated instruction uses a watched address. Nothing has changed yet: run it again with the interpreter, for the debugger.
static void RunWatchedInstruction()
{
	RunInstruction();
	SelectEngineFunctions();
	DreamcastDebug::UpdateHooks();
	LeaveBlock();
}

template<typename T, T(DYNACALL* Read)(u32)>
static T DYNACALL ReadWatched(u32 addr)
{
	if(IsWatched(addr, sizeof(T), false)) {
		RunWatchedInstruction();
	}
	return Read(addr);
}

template<typename T, void(DYNACALL* Write)(u32, T)>
static void DYNACALL WriteWatched(u32 addr, T value)
{
	if(IsWatched(addr, sizeof(T), true)) {
		RunWatchedInstruction();
	}
	Write(addr, value);
}

const void* DreamcastDebug::GetReadFunction(int size)
{
	switch(size) {
		case 1: return (const void*)ReadWatched<u8, addrspace::read8>;
		case 2: return (const void*)ReadWatched<u16, addrspace::read16>;
		case 4: return (const void*)ReadWatched<u32, addrspace::read32>;
		default: return (const void*)ReadWatched<u64, addrspace::read64>;
	}
}

const void* DreamcastDebug::GetWriteFunction(int size)
{
	switch(size) {
		case 1: return (const void*)WriteWatched<u8, addrspace::write8>;
		case 2: return (const void*)WriteWatched<u16, addrspace::write16>;
		case 4: return (const void*)WriteWatched<u32, addrspace::write32>;
		default: return (const void*)WriteWatched<u64, addrspace::write64>;
	}
}

//Called for the calls, too: those are found with their instruction
void debugger::subroutineCall()
{
	uint32_t vector = Sh4cntx.pc - Sh4cntx.vbr;
	if(DreamcastDebug::HasMainHooks && host && Sh4cntx.sr.BL && (vector == 0x100 || vector == 0x400 || vector == 0x600)) {
		if(vector == 0x600 && !hasException && DreamcastDebug::CurrentPosition == DreamcastDebug::Position::Access && IsCallOrReturn(currentOpCode)) {
			//RTE allows the interrupts again: the next one comes before the first instruction of the program, but after the end of RTE
			host->ProcessJump(DreamcastDebug::GetDebugAddress(currentAddress), currentOpCode, DreamcastDebug::GetDebugAddress(Sh4cntx.spc));
		}
		hasException = true;
		host->ProcessInterrupt(DreamcastCpuId::Main, DreamcastDebug::GetDebugAddress(Sh4cntx.spc), DreamcastDebug::GetDebugAddress(Sh4cntx.pc));
		if(DreamcastDebug::CurrentPosition == DreamcastDebug::Position::None) {
			//("Run to the next interrupt": stop at its first instruction)
			DreamcastDebug::UpdateHooks();
		}
	}
}

//---- Sound processor ----

uint32_t DreamcastDebug::GetSoundAddress(uint32_t addr)
{
	//(Two copies of the memory)
	addr &= 0xFFFFFF;
	return addr < 0x800000 ? addr & ARAM_MASK : addr;
}

uint32_t DreamcastDebug::ProcessSoundRead(uint32_t addr, uint32_t value, uint8_t size)
{
	host->ProcessRead(DreamcastCpuId::Sound, GetSoundAddress(addr), value, size);
	CheckAbort();
	return value;
}

uint32_t DreamcastDebug::ProcessSoundWrite(uint32_t addr, uint32_t value, uint8_t size)
{
	host->ProcessWrite(DreamcastCpuId::Sound, GetSoundAddress(addr), value, size);
	CheckAbort();
	return value;
}

//Clocks of the main processor for each sample (AICA_TICK in aica.cpp)
static constexpr uint32_t SampleClocks = 4535;

uint64_t DreamcastDebug::GetCycleCount(DreamcastCpuId cpu)
{
	if(cpu == DreamcastCpuId::Sound) {
		//The sound processor runs at once all the clocks of each sample (512). CYCL_CNT: those that are left.
		uint64_t lastSample = sh4_sched_now64() - sh4_sched_since_request(aica::aica_schid);
		return (lastSample + SampleClocks / 2) / SampleClocks * ARM_CYCLES_PER_SAMPLE - (int)aica::arm::arm_Reg[aica::arm::CYCL_CNT].I;
	}
	return sh4_sched_now64() + DreamcastSpeed::GetTime(Sh4cntx.cycle_counter);
}

void DreamcastDebug::RunSoundProcessor()
{
	using namespace aica::arm;
	using aica::aica_ram;

	Position previousPosition = CurrentPosition;
	CurrentPosition = Position::Sound;
	u32& nextAddress = arm_Reg[R15_ARM_NEXT].I;
	while((int)arm_Reg[CYCL_CNT].I > 0 && Arm7Enabled) {
		if(arm_Reg[INTR_PEND].I) {
			uint32_t returnAddress = nextAddress;
			CPUFiq();
			host->ProcessInterrupt(DreamcastCpuId::Sound, GetSoundAddress(returnAddress), GetSoundAddress(nextAddress));
		}
		host->ProcessInstruction(DreamcastCpuId::Sound, GetSoundAddress(nextAddress), *(u32*)&aica_ram[nextAddress & ARAM_MASK & ~3]);
		CheckAbort();

		//(The debugger can change the address)
		uint32_t opCode = *(u32*)&aica_ram[nextAddress & ARAM_MASK & ~3];
		arm_Reg[RN_PC].I = nextAddress + 8;
		nextAddress += 4;
		recompiler::interpret(opCode);
	}
	CurrentPosition = previousPosition;
}

//---- Hooks ----

void DreamcastDebug::SetHost(IDreamcastCoreHost* newHost)
{
	host = newHost;
}

void DreamcastDebug::SetHooks(const DreamcastHooks& newHooks)
{
	nextHooks = newHooks;
	hasNextHooks = !(nextHooks == hooks);
}

void DreamcastDebug::UpdateHooks()
{
	if(!hasNextHooks) {
		return;
	}
	hasNextHooks = false;

	bool hasNewMode = hooks.Main != nextHooks.Main;
	bool hasNewAccesses = !(hooks.Reads == nextHooks.Reads) || !(hooks.Writes == nextHooks.Writes);
	bool hasNewInstructions = !(hooks.Instructions == nextHooks.Instructions);
	bool hadSoundHooks = HasSoundHooks;
	hooks = nextHooks;
	HasMainHooks = hooks.Main != DreamcastHookMode::None;
	HasSoundHooks = hooks.Sound;
	WatchesMemory = hooks.Main == DreamcastHookMode::Selected && (!hooks.Reads.empty() || !hooks.Writes.empty());
	if(hasNewAccesses) {
		UpdateWatchedPages();
	}

	if(hasNewMode || (hooks.Main == DreamcastHookMode::Selected && (hasNewAccesses || hasNewInstructions))) {
		//The current translations contain the instructions that the debugger must see, or don't exist for those that it doesn't need anymore
		extern void (*ngen_FailedToFindBlock)();
		static void (*engineFunction)() = ngen_FailedToFindBlock;
		ngen_FailedToFindBlock = HasMainHooks ? RunBlock : engineFunction;
		Sh4Recompiler::Instance->ResetCache();
	}
	if(hadSoundHooks && !HasSoundHooks) {
		aica::arm::recompiler::flush();
	}
}

void DreamcastDebug::StartFrame()
{
	isFrameAborted = false;
	isInstructionKnown = isNextFrameKnown;
	isNextFrameKnown = false;
	CurrentPosition = Position::None;
	UpdateHooks();
}

void DreamcastDebug::ProcessStateSaved()
{
	//The duration of an instruction depends on the one before it (two can run at the same time)
	Sh4Recompiler::Instance->ResetTiming();
}

void DreamcastDebug::ProcessStateLoaded(bool isKnown)
{
	Sh4Recompiler::Instance->ResetTiming();
	isNextFrameKnown = isKnown;
}

void DreamcastDebug::AbortFrame()
{
	isFrameAborted = true;
	//The state is always between two instructions
	CurrentPosition = Position::Instruction;
}

bool DreamcastDebug::IsFrameAborted()
{
	return isFrameAborted;
}
