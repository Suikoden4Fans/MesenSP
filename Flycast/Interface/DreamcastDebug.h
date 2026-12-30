#pragma once
#include "types.h"
#include "hw/aica/aica_if.h"
#include "hw/arm7/arm_mem.h"
#include "DreamcastCore.h"

//Runs the instructions that the debugger must see one by one, with the engine's interpreters. All the others are still translated by
//the recompiler: a game has nearly its normal speed when only a few instructions are selected (see DreamcastHooks).
//
//The recompiler calls a function when it has no translation for the address of the program counter. This function is replaced: the
//selected instructions are never translated, so that it's called each time that one of them has to run. The functions below that say
//"Engine" are called by the engine (see patches/mesen.patch).
struct DreamcastDebug
{
	//What the console was doing when the debugger was called
	enum class Position
	{
		None,
		Instruction, //Before an instruction of the main processor
		DelaySlot, //Before the instruction that follows a jump, and that runs before it
		Access, //In the middle of an instruction of the main processor
		Sound //In the sound processor
	};

	static Position CurrentPosition;

	static bool HasMainHooks;
	static bool HasSoundHooks;
	static bool WatchesMemory;

	static void SetHost(IDreamcastCoreHost* host);

	//The hooks are used after the current instruction, or from the start of the next frame
	static void SetHooks(const DreamcastHooks& hooks);
	static void UpdateHooks();

	static void StartFrame();

	//The same instructions take the same time after a state is saved, and after it's loaded
	static void ProcessStateSaved();
	//isInstructionKnown: the state was saved while the debugger was stopped before its first instruction, which it already knows
	static void ProcessStateLoaded(bool isInstructionKnown);

	//A state was loaded while the debugger was stopped in the middle of a frame: this frame ends now
	static void AbortFrame();
	static bool IsFrameAborted();

	//Address without what selects the use of the cache, and without the copies of each memory
	static uint32_t GetDebugAddress(uint32_t addr);
	//Result of the MMU: the last 64 MB are the registers of the processor
	static uint32_t GetTranslatedAddress(uint32_t addr) { return (addr & 0x1C000000) == 0x1C000000 ? addr | 0xE0000000 : addr & 0x1FFFFFFF; }
	static uint32_t GetSoundAddress(uint32_t addr);

	static uint64_t GetCycleCount(DreamcastCpuId cpu);

	//---- Engine ----

	//Before each instruction that runs in the interpreter
	static void ProcessInstruction();

	//Decoder: true when the translation of a block must end before an instruction
	static bool EndsBlock(uint32_t blockAddress, uint32_t offset);
	static void ProcessNewBlock(uint32_t addr, uint32_t size);

	//Accesses of the translated instructions, when some addresses are watched
	static const void* GetReadFunction(int size);
	static const void* GetWriteFunction(int size);

	static void RunSoundProcessor();

	template<typename T>
	static T ReadSound(uint32_t addr)
	{
		T value = aica::arm::readMem<T>(addr);
		if(HasSoundHooks) {
			value = (T)ProcessSoundRead(addr, value, sizeof(T));
		}
		return value;
	}

	template<typename T>
	static void WriteSound(uint32_t addr, T value)
	{
		if(HasSoundHooks) {
			value = (T)ProcessSoundWrite(addr, value, sizeof(T));
		}
		aica::arm::writeMem<T>(addr, value);
	}

private:
	static uint32_t ProcessSoundRead(uint32_t addr, uint32_t value, uint8_t size);
	static uint32_t ProcessSoundWrite(uint32_t addr, uint32_t value, uint8_t size);
};
