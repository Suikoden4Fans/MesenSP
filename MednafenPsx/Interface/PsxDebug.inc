//The debugger's side of the engine: frozen memory, accesses and instructions. A part of PsxEngine.inc.

static PsxEngine::Host host = {};

//---- Memories ----

static uint32 GetMemorySize(PsxMemoryId id)
{
	switch(id) {
		case PsxMemoryId::WorkRam: return 0x200000;
		case PsxMemoryId::Scratchpad: return 0x400;
		case PsxMemoryId::VideoRam: return 0x100000;
		case PsxMemoryId::SoundRam: return 0x80000;
		case PsxMemoryId::MemoryCard1:
		case PsxMemoryId::MemoryCard2: return PsxCore::MemoryCardSize;
		case PsxMemoryId::Bios: return PsxCore::BiosSize;
		default: return 0;
	}
}

uint8_t* PsxEngine::GetMemory(PsxMemoryId id, uint32_t& size)
{
	size = 0;
	if(!CPU) {
		return nullptr;
	}
	size = GetMemorySize(id);
	switch(id) {
		case PsxMemoryId::WorkRam: return MainRAM.data8;
		case PsxMemoryId::Scratchpad: return CPU->GetScratchpad();
		case PsxMemoryId::VideoRam: return (uint8_t*)GPU.GPURAM;
		case PsxMemoryId::SoundRam: return SPU->GetSPURAM();
		case PsxMemoryId::MemoryCard1: return (uint8_t*)FIO->GetMemcard(0)->ReadNV();
		case PsxMemoryId::MemoryCard2: return (uint8_t*)FIO->GetMemcard(1)->ReadNV();
		case PsxMemoryId::Bios: return BIOSROM->data8;
		default: return nullptr;
	}
}

PsxAddress PsxCore::GetAbsoluteAddress(uint32_t addr)
{
	if(addr < 0x00800000) {
		return { (int32_t)(addr & 0x1FFFFF), PsxMemoryId::WorkRam };
	} else if(addr >= 0x1F800000 && addr < 0x1F800400) {
		return { (int32_t)(addr & 0x3FF), PsxMemoryId::Scratchpad };
	} else if(addr >= 0x1FC00000 && addr < 0x1FC80000) {
		return { (int32_t)(addr & 0x7FFFF), PsxMemoryId::Bios };
	}
	return {};
}

int64_t PsxCore::GetRelativeAddress(PsxAddress address)
{
	switch(address.Memory) {
		case PsxMemoryId::WorkRam: return address.Offset;
		case PsxMemoryId::Scratchpad: return 0x1F800000 + address.Offset;
		case PsxMemoryId::Bios: return 0x1FC00000 + address.Offset;
		default: return -1;
	}
}

//The debugger has 29-bit addresses, without the copies of the RAM. Returns false for the registers of the processor itself.
static bool ToDebuggerAddress(uint32 address, uint32& out)
{
	if(address >= 0xC0000000) {
		return false;
	}
	out = address & 0x1FFFFFFF;
	if(out < 0x00800000) {
		out &= 0x1FFFFF;
	}
	return true;
}

//---- Frozen memory ----

namespace PsxDebug
{
	bool hookCpu = false;
	bool hookDma = false;
	bool isVideoRamFrozen = false;
	bool isSoundRamFrozen = false;
	bool isFrameAborted = false;
}

static bool hookInstructions = false;
static bool hookAccesses = false;
static bool isRunning = false; //In RunFrame

static void ForgetInstruction(uint32 address);

struct FrozenMemory
{
	std::vector<uint8_t> Mask; //$FF for each frozen byte
	std::vector<uint8_t> Data;
	uint32_t Count = 0;
};

static FrozenMemory frozenMemory[(int)PsxMemoryId::Count];

//Blocks of 8 bytes of the video memory with at least 1 frozen byte
static std::vector<uint32_t> frozenVideoBlocks;

static void ProcessStep(const pscpu_timestamp_t timestamp, uint32 pc);
static void ProcessJump(uint32 from, uint32 to, bool exception);

static void UpdateHooks()
{
	auto isFrozen = [](PsxMemoryId id) { return frozenMemory[(int)id].Count > 0; };
	PsxDebug::hookCpu = hookInstructions || hookAccesses || isFrozen(PsxMemoryId::WorkRam) || isFrozen(PsxMemoryId::Scratchpad);
	PsxDebug::hookDma = hookAccesses || isFrozen(PsxMemoryId::WorkRam);
	PsxDebug::isVideoRamFrozen = isFrozen(PsxMemoryId::VideoRam);
	PsxDebug::isSoundRamFrozen = isFrozen(PsxMemoryId::SoundRam);
	if(CPU) {
		CPU->SetCPUHook(hookInstructions ? ProcessStep : nullptr, hookInstructions ? ProcessJump : nullptr);
	}
}

void PsxEngine::SetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool isFrozen)
{
	uint32_t size;
	const uint8_t* memory = GetMemory(id, size);
	if(!memory || offset >= size || id == PsxMemoryId::Bios || id == PsxMemoryId::MemoryCard1 || id == PsxMemoryId::MemoryCard2) {
		return;
	}
	count = std::min(count, size - offset);

	FrozenMemory& frozen = frozenMemory[(int)id];
	if(frozen.Mask.empty()) {
		if(!isFrozen) {
			return;
		}
		frozen.Mask.resize(size);
		frozen.Data.resize(size);
	}

	for(uint32_t i = offset; i < offset + count; i++) {
		if((frozen.Mask[i] != 0) != isFrozen) {
			frozen.Mask[i] = isFrozen ? 0xFF : 0;
			frozen.Data[i] = memory[i];
			frozen.Count += isFrozen ? 1 : -1;
		}
	}

	if(id == PsxMemoryId::VideoRam) {
		frozenVideoBlocks.clear();
		for(uint32_t i = 0; i < size && frozen.Count > 0; i += 8) {
			uint64_t mask;
			memcpy(&mask, frozen.Mask.data() + i, 8);
			if(mask) {
				frozenVideoBlocks.push_back(i);
			}
		}
	}
	UpdateHooks();
}

void PsxEngine::GetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool* out)
{
	const FrozenMemory& frozen = frozenMemory[(int)id];
	for(uint32_t i = 0; i < count; i++) {
		out[i] = frozen.Count > 0 && offset + i < frozen.Mask.size() && frozen.Mask[offset + i];
	}
}

void PsxEngine::RefreshFrozen()
{
	for(int id = 0; id < (int)PsxMemoryId::Count; id++) {
		if(frozenMemory[id].Count > 0) {
			uint32_t size;
			const uint8_t* memory = GetMemory((PsxMemoryId)id, size);
			if(memory) {
				memcpy(frozenMemory[id].Data.data(), memory, size);
			}
		}
	}
}

//Value that is really written to a memory
static uint32 FilterWrite(PsxMemoryId id, uint32 offset, uint32 value, unsigned size)
{
	const FrozenMemory& frozen = frozenMemory[(int)id];
	if(frozen.Count > 0) {
		for(unsigned i = 0; i < size; i++) {
			if(offset + i < frozen.Mask.size() && frozen.Mask[offset + i]) {
				value = (value & ~(0xFFU << (i * 8))) | ((uint32)frozen.Data[offset + i] << (i * 8));
			}
		}
	}
	return value;
}

uint16 PsxDebug::FilterSoundWrite(uint32 address, uint16 value)
{
	return (uint16)FilterWrite(PsxMemoryId::SoundRam, address * 2, value, 2);
}

//The graphics chip has written to its memory: the frozen bytes get their values back
void PsxDebug::RestoreVideoRam()
{
	const FrozenMemory& frozen = frozenMemory[(int)PsxMemoryId::VideoRam];
	uint8_t* memory = (uint8_t*)GPU.GPURAM;
	for(uint32_t block : frozenVideoBlocks) {
		uint64_t mask;
		uint64_t data;
		uint64_t current;
		memcpy(&mask, frozen.Mask.data() + block, 8);
		memcpy(&data, frozen.Data.data() + block, 8);
		memcpy(&current, memory + block, 8);
		current = (current & ~mask) | (data & mask);
		memcpy(memory + block, &current, 8);
	}
}

//---- Accesses ----

//The processor reads and writes 3 bytes at once with LWL, LWR, SWL and SWR: the debugger gets them one by one
template<typename F>
static uint32 ProcessBytes(uint32 address, uint32 value, unsigned size, F process)
{
	if(size != 3) {
		return process(address, value, size);
	}
	uint32 result = 0;
	for(unsigned i = 0; i < 3; i++) {
		result |= (process(address + i, (value >> (i * 8)) & 0xFF, 1) & 0xFF) << (i * 8);
	}
	return result;
}

uint32 PsxDebug::ProcessRead(uint32 address, uint32 value, unsigned size)
{
	uint32 addr;
	if(hookAccesses && ToDebuggerAddress(address, addr)) {
		return ProcessBytes(addr, value, size, [](uint32 a, uint32 v, unsigned s) { return host.ProcessRead(host.Context, a, v, (uint8_t)s, false); });
	}
	return value;
}

uint32 PsxDebug::ProcessWrite(uint32 address, uint32 value, unsigned size)
{
	uint32 addr;
	if(!ToDebuggerAddress(address, addr)) {
		return value;
	}
	if(hookAccesses) {
		value = ProcessBytes(addr, value, size, [](uint32 a, uint32 v, unsigned s) { return host.ProcessWrite(host.Context, a, v, (uint8_t)s, false); });
		ForgetInstruction(addr);
	}
	const PsxAddress target = PsxCore::GetAbsoluteAddress(addr);
	return target.Offset >= 0 ? FilterWrite(target.Memory, target.Offset, value, size) : value;
}

void PsxDebug::ProcessDmaRead(uint32 address, uint32 value)
{
	if(hookAccesses) {
		host.ProcessRead(host.Context, address, value, 4, true);
	}
}

uint32 PsxDebug::ProcessDmaWrite(uint32 address, uint32 value)
{
	if(hookAccesses) {
		value = host.ProcessWrite(host.Context, address, value, 4, true);
		ForgetInstruction(address);
	}
	return FilterWrite(PsxMemoryId::WorkRam, address, value, 4);
}

void PsxEngine::WriteMemory(PsxMemoryId id, uint32_t offset, uint8_t value)
{
	uint32_t size;
	uint8_t* memory = GetMemory(id, size);
	if(!memory || offset >= size) {
		return;
	}

	if(id == PsxMemoryId::MemoryCard1 || id == PsxMemoryId::MemoryCard2) {
		FIO->GetMemcard(id == PsxMemoryId::MemoryCard2)->WriteNV(&value, offset, 1);
		return;
	}

	memory[offset] = value;
	FrozenMemory& frozen = frozenMemory[(int)id];
	if(frozen.Count > 0) {
		frozen.Data[offset] = value;
	}
	if(id == PsxMemoryId::WorkRam || id == PsxMemoryId::Bios) {
		//The instruction may already be in the processor's cache
		const uint32 address = (id == PsxMemoryId::Bios ? 0x1FC00000 : 0) + (offset & ~3U);
		CPU->UpdateICache(address, MDFN_de32lsb(memory + (offset & ~3U)));
		ForgetInstruction(address);
	}
}

//---- Instructions ----

static pscpu_timestamp_t stepTimestamp = 0; //Clock of the processor before the last instruction, when the debugger's windows are open
static uint32 stepAddress = 0; //Address of this instruction
static bool isInStep = false; //The debugger was called for an instruction
static bool isMidFrame = false; //RunFrame continues a frame (after loading a state that was saved by the debugger)
static bool isPictureStarted = false;
static int64_t frameClocks = 0; //Since the start of the frame, already removed from the clock
static bool isStepProcessed = false; //After loading a state: the debugger already knows the next instruction

//While the processor waits for a value from the memory, it runs the next instructions, which don't need more time then
static int64_t instructionClock = -1; //Of the last instruction, since the start of the frame
static uint8_t instructionIndex = 0; //Among those that have the same clock

//The instructions that the debugger has seen in this frame, and that it doesn't need to see again (see PsxInstructionNeeds)
struct KnownInstruction
{
	uint32 OpCode;
	uint32 Count; //How many times it ran since then
};

static constexpr uint32 UnknownInstruction = 0xFFFFFFFF; //The debugger must see it (always, for an instruction that has this value)
static constexpr uint32 InstructionCount = (0x200000 + 0x80000) / 4; //Work RAM, BIOS
static constexpr uint32 MaxSkippedInstructions = 256; //In a row: the debugger may want to stop
static std::vector<KnownInstruction> knownInstructions;
static std::vector<uint32> usedInstructions; //Positions in this list
static uint32 skippedInstructions = 0;
static bool needInstructions = true;

static uint32 GetInstructionPosition(uint32 address)
{
	if(address < 0x200000) {
		return address / 4;
	}
	return address >= 0x1FC00000 && address < 0x1FC80000 ? (0x200000 + (address - 0x1FC00000)) / 4 : InstructionCount;
}

static void ForgetInstruction(uint32 address)
{
	const uint32 position = GetInstructionPosition(address);
	if(position < knownInstructions.size()) {
		knownInstructions[position].OpCode = UnknownInstruction;
	}
}

static void ResetInstructions()
{
	for(uint32 position : usedInstructions) {
		KnownInstruction& known = knownInstructions[position];
		if(known.Count > 0) {
			host.ProcessInstructionCount(host.Context, position < 0x80000 ? position * 4 : 0x1FC00000 + (position - 0x80000) * 4, known.Count);
		}
		known = { UnknownInstruction, 0 };
	}
	usedInstructions.clear();
	needInstructions = true;
}

pscpu_timestamp_t PsxDebug::GetTimestamp(pscpu_timestamp_t timestamp)
{
	return stepTimestamp;
}

static uint32 PeekInstruction(uint32 pc)
{
	uint32 instruction;
	if(!CPU->PeekCheckICache(pc, &instruction)) {
		instruction = CPU->PeekMem32(pc);
	}
	return instruction;
}

static void ProcessStep(const pscpu_timestamp_t timestamp, uint32 pc)
{
	stepTimestamp = timestamp;
	const uint32 instruction = PeekInstruction(pc);
	uint32 addr;
	if(CPU->IsInterruptPending(instruction) || (pc & 0x03) || !ToDebuggerAddress(pc, addr)) {
		//This instruction won't be run now
		return;
	}

	if(isStepProcessed) {
		isStepProcessed = false;
		return;
	}

	const int64_t clock = frameClocks + timestamp;
	instructionIndex = clock == instructionClock ? instructionIndex + 1 : 0;
	instructionClock = clock;
	stepAddress = addr;

	const uint32 position = GetInstructionPosition(addr);
	if(!needInstructions && skippedInstructions < MaxSkippedInstructions && position < InstructionCount) {
		KnownInstruction& known = knownInstructions[position];
		if(known.OpCode == instruction && instruction != UnknownInstruction) {
			known.Count++;
			skippedInstructions++;
			return;
		}
	}
	skippedInstructions = 0;

	isInStep = true;
	const uint8_t needs = host.ProcessInstruction(host.Context, addr, instruction);
	isInStep = false;

	needInstructions = (needs & PsxInstructionNeeds::SeeNext) != 0;
	if(!(needs & PsxInstructionNeeds::SeeAgain) && position < knownInstructions.size()) {
		knownInstructions[position].OpCode = instruction;
		usedInstructions.push_back(position);
	}
}

static void ProcessJump(uint32 from, uint32 to, bool exception)
{
	//EPC: the address where the BIOS continues after the exception. It's the one of the jump when its delay slot was interrupted.
	uint32 returnAddress;
	uint32 target;
	if(exception && ToDebuggerAddress(CPU->GetRegister(PS_CPU::GSREG_EPC, nullptr, 0), returnAddress) && ToDebuggerAddress(to, target)) {
		host.ProcessInterrupt(host.Context, returnAddress, target);
	}
}

//The state of the console can only be saved when all its parts are at the same time, and this time must be 0: this is what is done at
//the end of a frame
static void RebaseClock(pscpu_timestamp_t timestamp)
{
	ForceEventUpdates(timestamp);
	CDC->ResetTS();
	TIMER_ResetTS();
	DMA_ResetTS();
	GPU_ResetTS();
	FIO->ResetTS();
	RebaseTS(timestamp);
	frameClocks += timestamp;
}

static void RebaseStep()
{
	RebaseClock(stepTimestamp);
	stepTimestamp = 0;
	if(!Running) {
		//The end of the frame was just reached
		CPU->SetEventNT(0);
	}
}

void PsxEngine::SetHooks(bool instructions, bool accesses)
{
	if(hookInstructions != instructions || hookAccesses != accesses) {
		if(instructions && knownInstructions.empty()) {
			knownInstructions.resize(InstructionCount, { UnknownInstruction, 0 });
		}
		hookInstructions = instructions;
		hookAccesses = accesses;
		UpdateHooks();
	}
}

void PsxEngine::ClearDebugger()
{
	for(FrozenMemory& frozen : frozenMemory) {
		frozen = {};
	}
	frozenVideoBlocks.clear();
	hookInstructions = false;
	hookAccesses = false;
	knownInstructions = {};
	usedInstructions.clear();
	UpdateHooks();
}

bool PsxEngine::IsFrameAborted()
{
	return PsxDebug::isFrameAborted;
}

int64_t PsxEngine::GetFrameClocks()
{
	return frameClocks + (isRunning ? stepTimestamp : 0);
}

uint32_t PsxEngine::GetRegister(int id)
{
	return CPU ? CPU->GetRegister(PS_CPU::GSREG_GPR + (id & 0x1F), nullptr, 0) : 0;
}

uint8_t PsxEngine::GetInstructionIndex()
{
	return instructionIndex;
}

uint32_t PsxEngine::GetInstructionAddress()
{
	return stepAddress;
}

void PsxEngine::NeedInstructions()
{
	needInstructions = true;
}

void PsxEngine::ForgetInstructions()
{
	ResetInstructions();
}

uint32_t PsxEngine::GetProgramCounter()
{
	return CPU ? CPU->GetRegister(PS_CPU::GSREG_PC, nullptr, 0) : 0;
}

PsxRegisters PsxEngine::GetRegisters(bool withGte)
{
	PsxRegisters regs;
	if(!CPU) {
		return regs;
	}
	auto get = [](unsigned id) { return CPU->GetRegister(id, nullptr, 0); };
	for(int i = 1; i < 32; i++) {
		regs.R[i] = get(PS_CPU::GSREG_GPR + i);
	}
	regs.HI = get(PS_CPU::GSREG_HI);
	regs.LO = get(PS_CPU::GSREG_LO);
	regs.PC = get(PS_CPU::GSREG_PC);
	regs.NextPC = get(PS_CPU::GSREG_PC_NEXT);
	regs.IsDelaySlot = (get(PS_CPU::GSREG_IN_BD_SLOT) & 0x02) != 0;
	regs.OpCode = (regs.PC & 0x03) == 0 ? PeekInstruction(regs.PC) : 0;

	uint32 loadRegister;
	uint32 loadValue;
	CPU->GetLoadDelay(loadRegister, loadValue);
	if(loadRegister > 0 && loadRegister < 32) {
		regs.LoadRegister = (uint8_t)loadRegister;
		regs.LoadValue = loadValue;
	}

	regs.SR = get(PS_CPU::GSREG_SR);
	regs.CAUSE = get(PS_CPU::GSREG_CAUSE);
	regs.EPC = get(PS_CPU::GSREG_EPC);
	regs.BADA = get(PS_CPU::GSREG_BADA);
	regs.BPC = get(PS_CPU::GSREG_BPC);
	regs.BDA = get(PS_CPU::GSREG_BDA);
	regs.TAR = get(PS_CPU::GSREG_TAR);
	regs.DCIC = get(PS_CPU::GSREG_DCIC);
	regs.BDAM = get(PS_CPU::GSREG_BDAM);
	regs.BPCM = get(PS_CPU::GSREG_BPCM);
	for(int i = 0; i < 32 && withGte; i++) {
		regs.GteData[i] = GTE_ReadDR(i);
		regs.GteControl[i] = GTE_ReadCR(i);
	}
	regs.Halted = CPU->IsHalted();
	return regs;
}

void PsxEngine::SetRegisters(const PsxRegisters& regs)
{
	if(!CPU) {
		return;
	}
	const PsxRegisters old = GetRegisters();
	auto set = [](unsigned id, uint32_t value, uint32_t previous) {
		if(value != previous) {
			CPU->SetRegister(id, value);
		}
	};
	for(int i = 1; i < 32; i++) {
		set(PS_CPU::GSREG_GPR + i, regs.R[i], old.R[i]);
	}
	set(PS_CPU::GSREG_HI, regs.HI, old.HI);
	set(PS_CPU::GSREG_LO, regs.LO, old.LO);
	set(PS_CPU::GSREG_SR, regs.SR, old.SR);
	set(PS_CPU::GSREG_CAUSE, regs.CAUSE, old.CAUSE);
	set(PS_CPU::GSREG_EPC, regs.EPC, old.EPC);
	for(int i = 0; i < 32; i++) {
		if(regs.GteData[i] != old.GteData[i]) {
			GTE_WriteDR(i, regs.GteData[i]);
		}
		if(regs.GteControl[i] != old.GteControl[i]) {
			GTE_WriteCR(i, regs.GteControl[i]);
		}
	}
}

void PsxEngine::SetProgramCounter(uint32_t addr)
{
	if(CPU) {
		//Same segment as before, and not in the delay slot of a jump anymore
		const uint32 segment = CPU->GetRegister(PS_CPU::GSREG_PC, nullptr, 0) & 0xE0000000;
		const uint32 pc = (addr & 0x1FFFFFFC) | (segment ? segment : 0x80000000);
		CPU->SetRegister(PS_CPU::GSREG_PC, pc);
		CPU->SetRegister(PS_CPU::GSREG_PC_NEXT, pc + 4);
		CPU->SetRegister(PS_CPU::GSREG_IN_BD_SLOT, 0);
	}
}
