//Uses the debugger of a console with a 68000 and a Z80 like the application's windows do, while a test program (tests/Arcade/debug.s and
//debug.asm, tests/MD/debugger) runs in its own thread. Included by tools/arcade-check and tools/md-debugger-check.

#pragma once
#include <atomic>
#include "Debugger/Breakpoint.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/CdlManager.h"
#include "Debugger/CodeDataLogger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/DisassemblySearch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/ITraceLogger.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/LabelManager.h"
#include "Debugger/ScriptManager.h"

//What is different in each console
struct DebuggerTarget
{
	string Name;
	Emulator* Emu;
	CpuType Main;
	CpuType Sound;

	MemoryType MainMemory;
	MemoryType WorkRam; //At $FF0000
	MemoryType ProgramRom;
	MemoryType SoundMemory;
	MemoryType SoundProgram; //The memory that contains the program of the Z80
	MemoryType SoundRam;
	vector<MemoryType> OtherRam;

	bool IsSoundProgramEncrypted = false;
	uint32_t SoundVariables; //Address of the variables of the Z80's program
	uint32_t SoundRamOffset; //The same in SoundRam
	uint32_t SoundCommand; //Address that the Z80 reads
	uint32_t GraphicsAddress; //These 3 are used by the program of the 68000
	uint32_t SwitchesAddress;
	uint32_t CommandAddress;

	uint32_t ClocksPerLine; //of the 68000
	uint32_t ClocksPerFrame;
	uint32_t LineCount;
	uint32_t PositionsPerClock = 1; //Steps of the position in a line for one clock of the 68000

	string ScriptCpuNames[2]; //emu.cpuType
	string ScriptMemoryNames[3]; //emu.memType: both processors, work RAM
	string ScriptRegister; //emu.getState(): D4
	string ScreenSize;

	std::function<MdM68kState()> GetState;
	std::function<SmsCpuState()> GetSoundState;
	std::function<uint64_t()> GetSoundClock;
	std::function<void(uint32_t& line, uint32_t& cycle, uint32_t& frame)> GetVideoPosition;
	std::function<void(bool)> OpenWindows;
};

class DebuggerChecker
{
private:
	//The addresses of these labels are at $400 in the program of the 68000
	enum Label
	{
		Loop,
		StoreCounter,
		LoadCounter,
		CallFunction,
		AfterCallFunction,
		CallStack,
		AfterCallStack,
		CallTrap,
		AfterCallTrap,
		CallRepeated,
		AfterCallRepeated,
		StoreByte,
		StoreGraphics,
		SendCommand,
		Function,
		CallSub,
		AfterCallSub,
		SubFunction,
		StackFunction,
		HandleTrap,
		HandleVblank,
		CallPointer,
		AfterCallPointer,
		StoreTwice,
		ReadSwitches,
		LoopEnd
	};

	//And these at $200 in the one of the Z80
	enum SoundLabel
	{
		SoundLoop,
		StoreValue,
		SoundCall,
		AfterSoundCall,
		CallRst,
		AfterCallRst,
		Block,
		AfterBlock,
		Prefixed,
		SoundLoopEnd,
		SoundFunction,
		SoundCallSub,
		AfterSoundCallSub,
		SoundSubFunction,
		SoundInterrupt
	};

	static constexpr uint32_t Counter = 0x8000; //Offsets in the work RAM
	static constexpr uint32_t Result = 0x8004;
	static constexpr uint32_t Bytes = 0x8008;
	static constexpr uint32_t Frames = 0x8010;

	DebuggerTarget _target;
	std::function<void(string, bool)> _check;
	Emulator* _emu = nullptr;
	Debugger* _debugger = nullptr;
	const CpuType Main;
	const CpuType Sound;
	bool _ok = true;

	template<typename T>
	static bool WaitFor(T condition)
	{
		for(int i = 0; i < 10000; i++) {
			if(condition()) {
				return true;
			}
			std::this_thread::sleep_for(std::chrono::microseconds(500));
		}
		return false;
	}

	uint32_t ReadRam(uint32_t offset)
	{
		uint8_t* ram = (uint8_t*)_emu->GetMemory(_target.WorkRam).Memory;
		return (ram[offset] << 24) | (ram[offset + 1] << 16) | (ram[offset + 2] << 8) | ram[offset + 3];
	}

	uint32_t Get(Label label)
	{
		uint8_t* rom = (uint8_t*)_emu->GetMemory(_target.ProgramRom).Memory + 0x400 + label * 4;
		return (rom[0] << 24) | (rom[1] << 16) | (rom[2] << 8) | rom[3];
	}

	uint32_t GetSound(SoundLabel label) { return _debugger->GetMemoryDumper()->GetMemoryValue16(_target.SoundMemory, 0x200 + label * 2); }
	uint32_t GetSoundRam() { return _target.SoundVariables; }
	uint8_t ReadSound(uint32_t addr) { return _debugger->GetMemoryDumper()->GetMemoryValue(_target.SoundMemory, addr); }

	uint32_t GetPc(CpuType cpu) { return _debugger->GetProgramCounter(cpu, true); }
	MdM68kState GetState() { return _target.GetState(); }
	SmsCpuState GetSoundState() { return _target.GetSoundState(); }

	static string Hex(uint32_t value) { return HexUtilities::ToHex24(value); }

	void Expect(bool condition, string message)
	{
		if(!condition) {
			std::cout << "  " << message << "\n";
			_ok = false;
		}
	}

	void ExpectPc(CpuType cpu, uint32_t pc, string message)
	{
		uint32_t actual = GetPc(cpu);
		Expect(actual == pc, message + ": at " + Hex(actual) + ", expected " + Hex(pc));
	}

	void Done(string name)
	{
		_check("debugger, " + _target.Name + ": " + name, _ok);
		_ok = true;
	}

	bool WaitForBreak()
	{
		bool stopped = WaitFor([&]() { return _debugger->IsPaused() && _debugger->IsExecutionStopped(); });
		Expect(stopped, "not stopped");
		return stopped;
	}

	void Step(CpuType cpu, int32_t count, StepType type, BreakSource source = BreakSource::Unspecified)
	{
		_debugger->Step(cpu, count, type, source);
		WaitForBreak();
		if(type != StepType::CpuCycleStep) {
			CpuInstructionProgress progress = _debugger->GetInstructionProgress(cpu);
			Expect(progress.LastMemOperation.Type == MemoryOperationType::ExecOpCode && progress.CurrentCycle == progress.StartCycle, "step of type " + std::to_string((int)type) + " stopped in an instruction: " + Hex(GetPc(cpu)) + ", cycle " + std::to_string(progress.CurrentCycle - progress.StartCycle));
		}
	}

	static Breakpoint CreateBreakpoint(CpuType cpu, BreakpointTypeFlags type, MemoryType memType, uint32_t start, uint32_t end, string condition = "")
	{
		static uint32_t id = 0;
		Breakpoint bp;
		memset((void*)&bp, 0, sizeof(bp));
		bp._id = id++;
		bp._cpuType = cpu;
		bp._memoryType = memType;
		bp._type = type;
		bp._startAddr = start;
		bp._endAddr = end;
		bp._enabled = true;
		strcpy(bp._condition, condition.c_str());
		return bp;
	}

	void SetBreakpoints(vector<Breakpoint> breakpoints)
	{
		_debugger->SetBreakpoints(breakpoints.data(), (uint32_t)breakpoints.size());
	}

	//Runs until the breakpoint, then removes it
	void RunTo(Breakpoint breakpoint)
	{
		SetBreakpoints({ breakpoint });
		_debugger->Run();
		WaitForBreak();
		SetBreakpoints({});
	}

	void RunTo(CpuType cpu, uint32_t addr)
	{
		RunTo(CreateBreakpoint(cpu, BreakpointTypeFlags::Execute, DebugUtilities::GetCpuMemoryType(cpu), addr, addr));
		ExpectPc(cpu, addr, "breakpoint");
	}

	vector<StackFrameInfo> GetCallstack(CpuType cpu)
	{
		vector<StackFrameInfo> frames(512);
		uint32_t size = 0;
		_debugger->GetCallstackManager(cpu)->GetCallstack(frames.data(), size);
		frames.resize(size);
		return frames;
	}

	static bool IsFrame(const StackFrameInfo& frame, uint32_t source, uint32_t target, uint32_t returnAddress)
	{
		return frame.Source == source && frame.Target == target && frame.Return == returnAddress;
	}

	void CheckSteps()
	{
		RunTo(Main, Get(CallFunction));
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(Function), "step into BSR");
		Expect(GetState().D[0] == ReadRam(Counter), "register in the function");
		RunTo(Main, Get(SubFunction));
		vector<StackFrameInfo> frames = GetCallstack(Main);
		size_t count = frames.size();
		Expect(count == 2 && IsFrame(frames[count - 1], Get(CallSub), Get(SubFunction), Get(AfterCallSub)), "call stack: last function");
		Expect(count == 2 && IsFrame(frames[count - 2], Get(CallFunction), Get(Function), Get(AfterCallFunction)), "call stack: first function");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallSub), "step out");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallFunction), "step out twice");
		Expect(GetCallstack(Main).empty(), "call stack: size after the functions");
		Expect(GetState().D[0] == ReadRam(Counter) + 11, "result of the function");
		Done("68000, steps in functions");

		RunTo(Main, Get(CallFunction));
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallFunction), "step over BSR");
		Step(Main, 2, StepType::Step);
		ExpectPc(Main, Get(CallStack), "two steps");
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallStack), "step over JSR");
		Expect(GetState().D[2] == GetState().D[4] + 2, "result of this function");
		RunTo(Main, Get(CallStack));
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(StackFunction), "step into JSR");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallStack), "step out of this function");
		RunTo(Main, Get(CallPointer));
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(Function), "step into JSR (A3)");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallPointer), "step out of this function");
		RunTo(Main, Get(CallPointer));
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallPointer), "step over JSR (A3)");
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(StoreByte), "step over another instruction");
		Done("68000, steps over calls");

		RunTo(Main, Get(CallTrap));
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(HandleTrap), "step into TRAP");
		frames = GetCallstack(Main);
		Expect(frames.size() == 1 && frames.back().Return == Get(AfterCallTrap) && frames.back().Target == Get(HandleTrap), "call stack in TRAP");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallTrap), "step out of TRAP");
		Expect(GetState().D[3] == 77, "result of TRAP");
		RunTo(Main, Get(CallTrap));
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallTrap), "step over TRAP");

		RunTo(Main, Get(HandleVblank));
		frames = GetCallstack(Main);
		Expect(frames.size() > 0 && frames.back().Flags == StackFrameFlags::Irq && frames.back().Target == Get(HandleVblank), "call stack: interrupt");
		uint32_t returnAddress = frames.empty() ? 0 : frames.back().Return;
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, returnAddress, "step out of the interrupt");
		Step(Main, 1, StepType::RunToIrq);
		ExpectPc(Main, Get(HandleVblank), "run to the interrupt");
		uint32_t frame = ReadRam(Frames) >> 16;
		Step(Main, 1, StepType::RunToIrq);
		ExpectPc(Main, Get(HandleVblank), "run to the next interrupt");
		Expect((ReadRam(Frames) >> 16) == ((frame + 1) & 0xFFFF), "number of interrupts");
		Done("68000, exceptions and interrupts");

		//The stack always has the right size, wherever the interrupts come
		RunTo(Main, Get(Loop));
		for(int i = 0; i < 20; i++) {
			RunTo(Main, Get(HandleVblank));
			frames = GetCallstack(Main);
			size_t expected = 1;
			uint32_t pc = frames.empty() ? 0 : frames.back().Return;
			if(pc >= Get(Function) && pc < Get(HandleTrap)) {
				expected = pc >= Get(SubFunction) && pc < Get(StackFunction) && frames.size() >= 3 && frames[frames.size() - 2].Source == Get(CallSub) ? 3 : 2;
			} else if(pc >= Get(HandleTrap)) {
				expected = 2;
			}
			Expect(frames.size() == expected, "size of the call stack in an interrupt at " + Hex(pc) + ": " + std::to_string(frames.size()) + ", expected " + std::to_string(expected));
			Step(Main, 1, StepType::StepOut);
			ExpectPc(Main, pc, "step out of the interrupt");
			RunTo(Main, Get(Loop));
			Expect(GetCallstack(Main).empty(), "call stack after the interrupt");
		}
		Done("68000, interrupts at any place");
	}

	void CheckSoundSteps()
	{
		RunTo(Sound, GetSound(SoundCall));
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, GetSound(SoundFunction), "step into CALL");
		RunTo(Sound, GetSound(SoundSubFunction));
		vector<StackFrameInfo> frames = GetCallstack(Sound);
		size_t count = frames.size();
		Expect(count == 2 && IsFrame(frames[count - 1], GetSound(SoundCallSub), GetSound(SoundSubFunction), GetSound(AfterSoundCallSub)), "call stack: last function");
		Expect(count == 2 && IsFrame(frames[count - 2], GetSound(SoundCall), GetSound(SoundFunction), GetSound(AfterSoundCall)), "call stack: first function");
		Step(Sound, 1, StepType::StepOut);
		ExpectPc(Sound, GetSound(AfterSoundCallSub), "step out");
		Step(Sound, 1, StepType::StepOut);
		ExpectPc(Sound, GetSound(AfterSoundCall), "step out twice");
		RunTo(Sound, GetSound(SoundCall));
		Step(Sound, 1, StepType::StepOver);
		ExpectPc(Sound, GetSound(AfterSoundCall), "step over CALL");
		Expect(GetSoundState().A == (uint8_t)(GetSoundState().L + 3), "result of the function");
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, GetSound(CallRst), "step");
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, 0x10, "step into RST");
		Step(Sound, 1, StepType::StepOut);
		ExpectPc(Sound, GetSound(AfterCallRst), "step out of RST");
		RunTo(Sound, GetSound(CallRst));
		Step(Sound, 1, StepType::StepOver);
		ExpectPc(Sound, GetSound(AfterCallRst), "step over RST");
		RunTo(Sound, GetSound(Block));
		RunTo(Sound, GetSound(AfterBlock));
		for(int i = 0; i < 8; i++) {
			Expect(ReadSound(GetSoundRam() + 0x20 + i) == ReadSound(GetSoundRam() + i) || i >= 4, "copied byte " + std::to_string(i));
		}
		RunTo(Sound, GetSound(Prefixed));
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, GetSound(Prefixed) + 4, "instruction with a prefix");
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, GetSound(SoundLoopEnd), "instruction with two prefixes");
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, GetSound(SoundLoop), "jump");

		Step(Sound, 1, StepType::RunToIrq);
		ExpectPc(Sound, 0x38, "run to the interrupt");
		frames = GetCallstack(Sound);
		Expect(frames.size() > 0 && frames.back().Flags == StackFrameFlags::Irq, "call stack: interrupt");
		uint32_t returnAddress = frames.empty() ? 0 : frames.back().Return;
		Step(Sound, 1, StepType::StepOut);
		ExpectPc(Sound, returnAddress, "step out of the interrupt");
		Done("Z80, steps");
	}

	void CheckMemoryBreakpoints()
	{
		struct Case
		{
			const char* Name;
			CpuType Cpu;
			BreakpointTypeFlags Type;
			MemoryType MemType;
			uint32_t Address;
			uint32_t Pc;
			MemoryOperationType Operation;
			uint32_t OperationAddress;
		};
		uint32_t ram = GetSoundRam();
		uint32_t command = _target.SoundCommand;
		vector<Case> cases = {
			{ "write in the work RAM", Main, BreakpointTypeFlags::Write, _target.MainMemory, 0xFF8000, Get(StoreCounter), MemoryOperationType::Write, 0xFF8000 },
			{ "write in the work RAM, second half of a value", Main, BreakpointTypeFlags::Write, _target.MainMemory, 0xFF8003, Get(StoreCounter), MemoryOperationType::Write, 0xFF8002 },
			{ "write in the work RAM (memory type)", Main, BreakpointTypeFlags::Write, _target.WorkRam, 0x8000, Get(StoreCounter), MemoryOperationType::Write, 0xFF8000 },
			{ "read in the work RAM", Main, BreakpointTypeFlags::Read, _target.MainMemory, 0xFF8001, Get(LoadCounter), MemoryOperationType::Read, 0xFF8000 },
			{ "write of one byte", Main, BreakpointTypeFlags::Write, _target.MainMemory, 0xFF800A, Get(StoreByte), MemoryOperationType::Write, 0xFF800A },
			{ "write in another memory", Main, BreakpointTypeFlags::Write, _target.MainMemory, _target.GraphicsAddress + 1, Get(StoreGraphics), MemoryOperationType::Write, _target.GraphicsAddress },
			{ "MOVEM", Main, BreakpointTypeFlags::Write, _target.MainMemory, 0xFF804E, Get(StoreTwice), MemoryOperationType::Write, 0xFF804E },
			{ "read of the switches", Main, BreakpointTypeFlags::Read, _target.MainMemory, _target.SwitchesAddress, Get(ReadSwitches), MemoryOperationType::Read, _target.SwitchesAddress },
			{ "write in a register", Main, BreakpointTypeFlags::Write, _target.MainMemory, _target.CommandAddress, Get(SendCommand), MemoryOperationType::Write, _target.CommandAddress },
			{ "write of the Z80", Sound, BreakpointTypeFlags::Write, _target.SoundMemory, ram + 1, GetSound(StoreValue), MemoryOperationType::Write, ram + 1 },
			{ "write of the Z80 (memory type)", Sound, BreakpointTypeFlags::Write, _target.SoundRam, _target.SoundRamOffset + 2, GetSound(AfterSoundCall), MemoryOperationType::Write, ram + 2 },
			{ "read of the Z80", Sound, BreakpointTypeFlags::Read, _target.SoundMemory, command, GetSound(AfterCallRst), MemoryOperationType::Read, command },
			{ "LDIR", Sound, BreakpointTypeFlags::Write, _target.SoundMemory, ram + 0x25, GetSound(Block), MemoryOperationType::Write, ram + 0x25 },
			{ "write with IX", Sound, BreakpointTypeFlags::Write, _target.SoundMemory, ram + 0x12, GetSound(Prefixed), MemoryOperationType::Write, ram + 0x12 },
		};

		for(Case& test : cases) {
			RunTo(CreateBreakpoint(test.Cpu, test.Type, test.MemType, test.Address, test.Address));
			ExpectPc(test.Cpu, test.Pc, test.Name);
			MemoryOperationInfo operation = _debugger->GetInstructionProgress(test.Cpu).LastMemOperation;
			Expect(operation.Type == test.Operation, string(test.Name) + ": type of access " + std::to_string((int)operation.Type));
			//(A word has two bytes)
			uint32_t mask = test.Cpu == Main ? ~1 : ~0;
			Expect((operation.Address & mask) == (test.OperationAddress & mask), string(test.Name) + ": address " + Hex(operation.Address));
		}
		Done("breakpoints on memory accesses");

		//The value is the number of loops
		uint32_t value = (ReadRam(Counter) + 5) & 0xFFFF;
		RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Write, _target.MainMemory, 0xFF8002, 0xFF8002, "value == " + std::to_string(value)));
		ExpectPc(Main, Get(StoreCounter), "value of a write");
		Expect((GetState().D[4] & 0xFFFF) == value, "value of D4");
		value = ReadRam(Counter) + 5;
		RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Execute, _target.MainMemory, Get(CallFunction), Get(CallFunction), "d4 == " + std::to_string(value)));
		ExpectPc(Main, Get(CallFunction), "value of a register");
		Expect(GetState().D[4] == value, "value of D4");
		value += 3;
		RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Execute, _target.MainMemory, Get(SubFunction), Get(SubFunction), "[$FF8003] == " + std::to_string(value & 0xFF) + " && {$FF8002} == " + std::to_string(value & 0xFFFF)));
		Expect((GetState().D[4] & 0xFF) == (value & 0xFF), "value in the memory");

		value = (ReadSound(GetSoundRam()) + 7) & 0xFF;
		RunTo(CreateBreakpoint(Sound, BreakpointTypeFlags::Execute, _target.SoundMemory, GetSound(AfterSoundCall), GetSound(AfterSoundCall), "a == " + std::to_string((value + 3) & 0xFF) + " && l == " + std::to_string(value)));
		Expect(GetSoundState().L == value, "value of L");
		ExpectPc(Sound, GetSound(AfterSoundCall), "values of the Z80's registers");
		Done("breakpoints with a condition");
	}

	struct Position
	{
		uint32_t Pc[2];
		uint32_t Main[18];
		uint32_t Sound[13];
		uint32_t Scanline;
		uint32_t Cycle;
		uint32_t Frame;
		uint64_t Cycles[2];

		bool operator==(const Position& other) const { return memcmp(this, &other, sizeof(Position)) == 0; }
	};

	Position GetPosition()
	{
		Position position;
		memset((void*)&position, 0, sizeof(position));
		MdM68kState state = GetState();
		position.Pc[0] = state.PC;
		for(int i = 0; i < 8; i++) {
			position.Main[i] = state.D[i];
			position.Main[8 + i] = state.A[i];
		}
		position.Main[16] = state.SR;
		position.Main[17] = state.Usp;
		SmsCpuState sound = GetSoundState();
		position.Pc[1] = sound.PC;
		uint32_t registers[13] = { sound.A, sound.Flags, sound.B, sound.C, sound.D, sound.E, sound.H, sound.L, sound.SP, sound.R, sound.IXL, sound.IFF1, sound.WZ };
		memcpy(position.Sound, registers, sizeof(registers));
		_target.GetVideoPosition(position.Scanline, position.Cycle, position.Frame);
		position.Cycles[0] = state.CycleCount;
		position.Cycles[1] = _target.GetSoundClock();
		return position;
	}

	static string GetDifferences(const Position& actual, const Position& expected)
	{
		string text;
		auto add = [&](string name, uint64_t a, uint64_t b) {
			if(a != b) {
				text += (text.empty() ? "" : ", ") + name + " " + HexUtilities::ToHex(a) + " (expected " + HexUtilities::ToHex(b) + ")";
			}
		};
		add("PC", actual.Pc[0], expected.Pc[0]);
		add("Z80 PC", actual.Pc[1], expected.Pc[1]);
		for(int i = 0; i < 18; i++) {
			add("register " + std::to_string(i), actual.Main[i], expected.Main[i]);
		}
		for(int i = 0; i < 13; i++) {
			add("Z80 register " + std::to_string(i), actual.Sound[i], expected.Sound[i]);
		}
		add("line", actual.Scanline, expected.Scanline);
		add("cycle", actual.Cycle, expected.Cycle);
		add("frame", actual.Frame, expected.Frame);
		add("cycles", actual.Cycles[0], expected.Cycles[0]);
		add("Z80 cycles", actual.Cycles[1], expected.Cycles[1]);
		return text;
	}

	void ExpectPosition(const Position& actual, const Position& expected, string message)
	{
		Expect(actual == expected, message + ": " + GetDifferences(actual, expected));
	}

	uint32_t GetRamChecksum()
	{
		uint32_t checksum = 0;
		vector<MemoryType> types = _target.OtherRam;
		types.insert(types.end(), { _target.WorkRam, _target.SoundRam });
		for(MemoryType type : types) {
			ConsoleMemoryInfo memory = _emu->GetMemory(type);
			if(memory.Size) {
				checksum = UpdateChecksum(checksum, memory.Memory, memory.Size);
			}
		}
		return checksum;
	}

	void CheckTimeSteps()
	{
		RunTo(Main, Get(CallFunction));
		uint32_t frame = _emu->GetFrameCount();
		Step(Main, 1, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_emu->GetFrameCount() == frame + 1, "one frame");
		Step(Main, 3, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_emu->GetFrameCount() == frame + 4, "three frames");

		RunTo(Main, Get(CallFunction));
		Position start = GetPosition();
		Step(Main, 1, StepType::PpuScanline, BreakSource::PpuStep);
		Position end = GetPosition();
		uint64_t clocks = end.Cycles[0] - start.Cycles[0];
		uint32_t margin = 200 * _target.PositionsPerClock;
		//(The time that the 68000 waits for the memory isn't always in its clocks)
		Expect(clocks >= _target.ClocksPerLine - 8 && clocks < _target.ClocksPerLine + 200, "one line: " + std::to_string(clocks) + " clocks");
		Expect(end.Scanline == (start.Scanline + 1) % _target.LineCount || end.Cycle < margin, "line " + std::to_string(end.Scanline) + " after line " + std::to_string(start.Scanline));
		for(int target : { 100, 100, 240, 0 }) {
			uint32_t previous = _emu->GetFrameCount();
			Step(Main, target, StepType::SpecificScanline, BreakSource::PpuStep);
			Position position = GetPosition();
			Expect(position.Scanline == (uint32_t)target && position.Cycle < margin, "line " + std::to_string(target) + ": " + std::to_string(position.Scanline) + ", " + std::to_string(position.Cycle));
			Expect(_emu->GetFrameCount() <= previous + 1, "line " + std::to_string(target) + ": number of frames");
		}

		_debugger->PauseOnNextFrame();
		WaitForBreak();
		frame = _emu->GetFrameCount();
		_debugger->PauseOnNextFrame();
		WaitForBreak();
		Expect(_emu->GetFrameCount() == frame + 1, "run a single frame");

		//Steps for the other processor
		RunTo(Sound, GetSound(SoundCall));
		frame = _emu->GetFrameCount();
		Step(Sound, 1, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_emu->GetFrameCount() == frame + 1, "one frame (Z80)");
		Done("frame and line steps");
	}

	//The application's windows use the debugger in other threads: each time, the emulation stops between 2 instructions of the 68000
	void CheckStepsWithWindows()
	{
		std::atomic<bool> stop = false;
		std::atomic<uint32_t> errorCount = 0;
		std::atomic<uint32_t> count = 0;
		auto useDebugger = [&]() {
			while(!stop) {
				{
					DebugBreakHelper helper(_debugger);
					uint64_t clock = _emu->GetMasterClock();
					auto start = std::chrono::steady_clock::now();
					while(std::chrono::steady_clock::now() - start < std::chrono::microseconds(count % 3 * 10)) {}
					if(_emu->GetMasterClock() != clock) {
						errorCount++;
					}
					count++;
				}
				std::this_thread::sleep_for(std::chrono::microseconds(100));
			}
		};
		std::thread window(useDebugger);
		for(CpuType cpu : { Main, Sound }) {
			for(int i = 0; i < 30; i++) {
				Step(cpu, 1 + i % 3, StepType::PpuFrame);
				Step(cpu, 1 + i, StepType::PpuScanline);
				Step(cpu, 1 + i, StepType::Step);
			}
		}
		Expect(count > 100, "number of accesses: " + std::to_string(count));
		Expect(errorCount == 0, "the emulation wasn't stopped " + std::to_string(errorCount) + " times of " + std::to_string(count));
		Done("steps while a window uses the debugger");

		//The same while the game runs, and while another part of the application stops it at the end of a picture
		_debugger->Run();
		count = 0;
		errorCount = 0;
		uint32_t frame = _emu->GetFrameCount();
		std::thread otherWindow(useDebugger);
		for(int i = 0; i < 500; i++) {
			auto lock = _emu->AcquireLock(false);
			std::this_thread::sleep_for(std::chrono::microseconds(i % 5 * 50));
		}
		Expect(!_debugger->IsPaused(), "the game stopped by itself");
		stop = true;
		window.join();
		otherWindow.join();
		Expect(_emu->GetFrameCount() > frame, "the game didn't run");
		Expect(errorCount == 0, "the emulation wasn't stopped " + std::to_string(errorCount) + " times of " + std::to_string(count));
		Done("debugger used by several threads while the game runs");
	}

	void CheckChanges()
	{
		//Registers
		RunTo(Main, Get(Function));
		MdM68kState state = GetState();
		state.D[0] = 1000;
		state.A[5] = 0x12345678;
		state.SR ^= 1;
		uint32_t sr = state.SR;
		_debugger->SetCpuState(state, Main);
		Expect(GetState().D[0] == 1000 && GetState().A[5] == 0x12345678 && GetState().SR == sr && GetPc(Main) == Get(Function), "registers");
		RunTo(Main, Get(AfterCallSub));
		Expect(GetState().D[0] == 1010, "result with another value");

		//Next instruction
		RunTo(Main, Get(Loop));
		_debugger->SetProgramCounter(Main, Get(CallStack));
		ExpectPc(Main, Get(CallStack), "next instruction");
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(StackFunction), "after the next instruction");
		Step(Main, 1, StepType::StepOut);
		_debugger->SetProgramCounter(Main, Get(StoreByte));
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(StoreGraphics), "after another instruction");

		//The program's memory is changed while the processor is stopped just before it
		uint32_t addr = Get(SubFunction) + 2; //ADDQ.L #1,D0
		RunTo(Main, Get(SubFunction));
		uint32_t value = GetState().D[0];
		_debugger->GetMemoryDumper()->SetMemoryValue(_target.ProgramRom, addr, 0x5E); //ADDQ.L #7,D0
		RunTo(Main, Get(AfterCallSub));
		Expect(GetState().D[0] == value + 11, "changed program: " + std::to_string(GetState().D[0] - value));
		_debugger->GetMemoryDumper()->SetMemoryValue(_target.ProgramRom, addr, 0x52);
		RunTo(Main, Get(CallSub));
		value = GetState().D[0];
		RunTo(Main, Get(AfterCallSub));
		Expect(GetState().D[0] == value + 5, "previous program");
		Done("68000, changing registers, the next instruction and the program");

		RunTo(Sound, GetSound(SoundFunction));
		SmsCpuState sound = GetSoundState();
		sound.A = 0x40;
		_debugger->SetCpuState(sound, Sound);
		RunTo(Sound, GetSound(AfterSoundCall));
		Expect(GetSoundState().A == 0x43, "register of the Z80");
		_debugger->SetProgramCounter(Sound, GetSound(SoundLoop));
		ExpectPc(Sound, GetSound(SoundLoop), "next instruction of the Z80");
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, GetSound(StoreValue), "after the next instruction of the Z80");
		if(!_target.IsSoundProgramEncrypted) {
			addr = GetSound(SoundSubFunction);
			_debugger->GetMemoryDumper()->SetMemoryValue(_target.SoundProgram, addr, 0x3D); //DEC A
			RunTo(Sound, GetSound(SoundCall));
			value = GetSoundState().A;
			Step(Sound, 1, StepType::StepOver);
			Expect(GetSoundState().A == (uint8_t)(value + 1), "changed program of the Z80");
			_debugger->GetMemoryDumper()->SetMemoryValue(_target.SoundProgram, addr, 0x3C);
			RunTo(Sound, GetSound(SoundCall));
			value = GetSoundState().A;
			Step(Sound, 1, StepType::StepOver);
			Expect(GetSoundState().A == (uint8_t)(value + 3), "previous program of the Z80");
		}
		Done("Z80, changing registers, the next instruction and the program");
	}

	vector<Position> RecordSteps(CpuType cpu)
	{
		vector<Position> positions;
		for(int i = 0; i < 40; i++) {
			Step(cpu, 1 + i % 5, StepType::Step);
			positions.push_back(GetPosition());
		}
		for(int i = 0; i < 3; i++) {
			Step(Main, 1, StepType::PpuFrame);
			positions.push_back(GetPosition());
		}
		return positions;
	}

	void ExpectSame(vector<Position> actual, vector<Position> expected)
	{
		for(size_t i = 0; i < expected.size(); i++) {
			if(i < expected.size() - 3) {
				//The Z80 only runs when the 68000 needs it. Loading a state ends the frame: this is one more time.
				for(vector<Position>* positions : { &actual, &expected }) {
					Position& position = (*positions)[i];
					position.Pc[1] = 0;
					position.Cycles[1] = 0;
					memset(position.Sound, 0, sizeof(position.Sound));
				}
			}
			if(!(actual[i] == expected[i])) {
				ExpectPosition(actual[i], expected[i], "step " + std::to_string(i));
				break;
			}
		}
	}

	void CheckStates()
	{
		//The processors run the same instructions after loading a state that was saved in the middle of a frame
		for(uint32_t address : { Get(CallSub), Get(SubFunction), Get(HandleVblank), Get(CallTrap), Get(StoreTwice) }) {
			RunTo(Main, address);
			stringstream saved;
			{
				//(The application also stops the game before saving)
				auto lock = _emu->AcquireLock();
				_emu->GetSaveStateManager()->SaveState(saved);
			}
			WaitForBreak();
			Position start = GetPosition();
			ExpectPc(Main, address, "position after saving the state");
			vector<Position> positions = RecordSteps(Main);
			uint32_t memory = GetRamChecksum();
			for(int i = 0; i < 2; i++) {
				if(i == 1) {
					RunTo(Sound, GetSound(SoundFunction));
				}
				{
					auto lock = _emu->AcquireLock();
					saved.clear();
					saved.seekg(0);
					Expect(_emu->GetSaveStateManager()->LoadState(saved), "state loaded");
					_emu->ProcessEvent(EventType::StateLoaded);
				}
				WaitForBreak();
				ExpectPosition(GetPosition(), start, "position after loading the state");
				ExpectSame(RecordSteps(Main), positions);
				Expect(GetRamChecksum() == memory, "memory after 3 frames");
			}
		}
		Done("states saved in the middle of a frame");

		//Saved while the Z80 is stopped: the board goes to the next instruction of the 68000
		for(uint32_t address : { GetSound(SoundFunction), GetSound(Block), GetSound(SoundInterrupt) }) {
			RunTo(Sound, address);
			stringstream saved;
			{
				auto lock = _emu->AcquireLock();
				_emu->GetSaveStateManager()->SaveState(saved);
			}
			WaitForBreak();
			Position start = GetPosition();
			vector<Position> positions = RecordSteps(Main);
			{
				auto lock = _emu->AcquireLock();
				saved.seekg(0);
				Expect(_emu->GetSaveStateManager()->LoadState(saved), "state loaded");
				_emu->ProcessEvent(EventType::StateLoaded);
			}
			WaitForBreak();
			ExpectPosition(GetPosition(), start, "position after loading the state");
			ExpectSame(RecordSteps(Main), positions);
		}
		Done("states saved while the Z80 is stopped");
	}

	void CheckStepBack()
	{
		_emu->GetSettings()->GetPreferences().RewindBufferSize = 300;
		_debugger->Run();
		uint32_t frame = _emu->GetFrameCount();
		WaitFor([&]() { return _emu->GetFrameCount() > frame + 70; });

		Expect(_debugger->GetDebuggerFeatures(Main).StepBack && !_debugger->GetDebuggerFeatures(Sound).StepBack, "processors with step back");
		RunTo(Main, Get(CallFunction));
		vector<uint32_t> addresses;
		for(int i = 0; i < 20; i++) {
			addresses.push_back(GetPc(Main));
			Step(Main, 1, StepType::Step);
		}
		for(int i = 19; i >= 0; i--) {
			Step(Main, (int)StepBackType::Instruction, StepType::StepBack);
			uint32_t pc = GetPc(Main);
			if(pc != addresses[i]) {
				Expect(false, "step back to instruction " + std::to_string(i) + ": at " + Hex(pc) + ", expected " + Hex(addresses[i]));
				break;
			}
		}
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, addresses[1], "step after the steps back");

		RunTo(Main, Get(Loop));
		Position start = GetPosition();
		Step(Main, (int)StepBackType::Scanline, StepType::StepBack);
		uint64_t clocks = start.Cycles[0] - GetPosition().Cycles[0];
		uint32_t lineClocks = _target.ClocksPerLine;
		Expect(clocks >= lineClocks - 200 && clocks <= lineClocks + 200, "one line back: " + std::to_string(clocks));
		RunTo(Main, Get(Loop));
		start = GetPosition();
		Step(Main, (int)StepBackType::Frame, StepType::StepBack);
		clocks = start.Cycles[0] - GetPosition().Cycles[0];
		uint32_t frameClocks = _target.ClocksPerFrame;
		Expect(clocks >= frameClocks - 200 && clocks <= frameClocks + 200, "one frame back: " + std::to_string(clocks));
		_emu->GetSettings()->GetPreferences().RewindBufferSize = 0;
		Done("step back");
	}

	void CheckTraceLogger()
	{
		auto trace = [&](CpuType cpu, const char* format, std::function<void()> run) {
			unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
			options->Enabled = true;
			strcpy(options->Format, format);
			_debugger->GetTraceLogger(cpu)->SetOptions(*options);
			_debugger->ClearExecutionTrace();
			run();
			vector<TraceRow> rows(20);
			uint32_t rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 20);
			options->Enabled = false;
			_debugger->GetTraceLogger(cpu)->SetOptions(*options);
			//The last rows are returned first
			vector<string> text;
			for(uint32_t i = 0; i < rowCount; i++) {
				text.insert(text.begin(), (char*)rows[i].LogOutput);
			}
			return text;
		};
		auto expect = [&](const vector<string>& rows, const vector<string>& expected) {
			Expect(rows.size() == expected.size(), "number of rows in the trace: " + std::to_string(rows.size()));
			for(size_t i = 0; i < std::min(rows.size(), expected.size()); i++) {
				Expect(rows[i].compare(0, expected[i].size(), expected[i]) == 0, "trace: " + rows[i] + ", expected " + expected[i]);
			}
		};

		auto hex16 = [](uint32_t value) { return HexUtilities::ToHex((uint16_t)value); };
		RunTo(Main, Get(Function));
		uint32_t value = GetState().D[0];
		vector<string> rows = trace(Main, "[PC,4h] [Disassembly] | D0 [D0,8h]", [&]() { Step(Main, 5, StepType::Step); });
		expect(rows, {
							 hex16(Get(CallSub)) + " BSR.S $" + Hex(Get(SubFunction)) + " | D0 " + HexUtilities::ToHex32(value + 5),
							 hex16(Get(SubFunction)) + " ADDQ.L #4,D0 | D0 " + HexUtilities::ToHex32(value + 5),
							 hex16(Get(SubFunction) + 2) + " ADDQ.L #1,D0 | D0 " + HexUtilities::ToHex32(value + 9),
							 hex16(Get(SubFunction) + 4) + " RTS | D0 " + HexUtilities::ToHex32(value + 10),
							 hex16(Get(AfterCallSub)) + " ADDQ.L #1,D0 | D0 " + HexUtilities::ToHex32(value + 10),
						 });

		//Addresses and values of the memory: from the absolute address, the stack, and a register
		RunTo(Main, Get(LoadCounter) - 2);
		value = GetState().D[4];
		rows = trace(Main, "[PC,4h] [Disassembly][EffectiveAddress] [MemoryValue,h]", [&]() { Step(Main, 1, StepType::Step); });
		expect(rows, { hex16(Get(LoadCounter)) + " MOVE.L ($FF8000).L,D0 = $" + HexUtilities::ToHex32(value) });
		RunTo(Main, Get(CallStack));
		uint32_t sp = GetState().A[7];
		rows = trace(Main, "[PC,4h] [Disassembly][EffectiveAddress] [MemoryValue,h]", [&]() { Step(Main, 1, StepType::Step); });
		expect(rows, { hex16(Get(StackFunction)) + " MOVE.L $04(A7),D2 [$" + Hex(sp) + "] = $" + HexUtilities::ToHex32(value) });

		RunTo(Sound, GetSound(SoundFunction));
		value = GetSoundState().A;
		auto hex8 = [](uint32_t number) { return HexUtilities::ToHex((uint8_t)number); };
		rows = trace(Sound, "[PC,h] [Disassembly] | A [A,2h]", [&]() { Step(Sound, 4, StepType::Step); });
		expect(rows, {
							 HexUtilities::ToHex(GetSound(SoundCallSub)) + " CALL $" + hex16(GetSound(SoundSubFunction)) + " | A " + hex8(value + 2),
							 HexUtilities::ToHex(GetSound(SoundSubFunction)) + " INC A | A " + hex8(value + 2),
							 HexUtilities::ToHex(GetSound(SoundSubFunction) + 1) + " RET | A " + hex8(value + 3),
							 HexUtilities::ToHex(GetSound(AfterSoundCallSub)) + " RET | A " + hex8(value + 3),
						 });
		Done("trace logger");
	}

	vector<string> GetLines(CpuType cpu, uint32_t addr, uint32_t count)
	{
		vector<CodeLineData> lines(count);
		vector<string> text;
		uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(cpu, addr, lines.data(), count);
		for(uint32_t i = 0; i < lineCount; i++) {
			if(lines[i].Text[0]) {
				text.push_back(Hex(lines[i].Address) + " " + (char*)lines[i].Text);
			}
		}
		return text;
	}

	void CheckDisassembly()
	{
		auto expectLines = [&](const vector<string>& text, const vector<string>& expectedText) {
			for(size_t i = 0; i < expectedText.size(); i++) {
				string line = i < text.size() ? text[i] : "";
				Expect(line.compare(0, expectedText[i].size(), expectedText[i]) == 0, "disassembly: " + line + ", expected " + expectedText[i]);
			}
		};
		expectLines(GetLines(Main, Get(Loop), 12), {
																	 Hex(Get(Loop)) + " ADDQ.L #1,D4",
																	 Hex(Get(StoreCounter)) + " MOVE.L D4,($FF8000).L",
																	 Hex(Get(LoadCounter) - 2) + " NOP",
																	 Hex(Get(LoadCounter)) + " MOVE.L ($FF8000).L,D0",
																	 Hex(Get(CallFunction)) + " BSR.W $" + Hex(Get(Function)),
																	 Hex(Get(AfterCallFunction)) + " MOVE.L D0,($FF8004).L",
																 });
		string ram = "$" + HexUtilities::ToHex((uint8_t)(GetSoundRam() >> 8));
		auto hex16 = [](uint32_t addr) { return HexUtilities::ToHex((uint16_t)addr); };
		expectLines(GetLines(Sound, GetSound(SoundLoop), 24), {
																					Hex(GetSound(SoundLoop)) + " INC HL",
																					Hex(GetSound(StoreValue)) + " LD (" + ram + "00), HL",
																					Hex(GetSound(SoundCall) - 1) + " LD A, L",
																					Hex(GetSound(SoundCall)) + " CALL $" + hex16(GetSound(SoundFunction)),
																					Hex(GetSound(AfterSoundCall)) + " LD (" + ram + "02), A",
																					Hex(GetSound(CallRst)) + " RST $10",
																				});
		expectLines(GetLines(Sound, GetSound(Block), 12), {
																			  Hex(GetSound(Block)) + " LDIR",
																			  Hex(GetSound(AfterBlock)) + " POP HL",
																			  Hex(GetSound(Prefixed)) + " LD (IX+$02), $5A",
																			  Hex(GetSound(Prefixed) + 4) + " BIT 3, (IX+$02)",
																			  Hex(GetSound(SoundLoopEnd)) + " JR $" + hex16(GetSound(SoundLoop)),
																		  });

		//What was run is known as code, and what was read as data
		CodeDataLogger* logger = _debugger->GetCdlManager()->GetCodeDataLogger(_target.ProgramRom);
		Expect(logger && logger->IsCode(Get(Loop)) && logger->IsCode(Get(SubFunction)) && !logger->IsCode(0x400) && logger->IsSubEntryPoint(Get(SubFunction)) && logger->IsSubEntryPoint(Get(HandleVblank)), "code and data of the 68000");
		logger = _debugger->GetCdlManager()->GetCodeDataLogger(_target.SoundProgram);
		//(Only programs in a ROM have this log)
		Expect(!logger || (logger->IsCode(GetSound(SoundLoop)) && logger->IsSubEntryPoint(GetSound(SoundSubFunction)) && !logger->IsCode(0x200)), "code and data of the Z80");

		//Values of the memory beside the instructions
		DebugConfig& cfg = _emu->GetSettings()->GetDebugConfig();
		cfg.ShowMemoryValues = true;
		RunTo(Main, Get(StoreCounter));
		vector<CodeLineData> lines(4);
		_debugger->GetDisassembler()->GetDisassemblyOutput(Main, Get(StoreCounter), lines.data(), 4);
		Expect(lines[0].EffectiveAddress.Address == 0xFF8000 && lines[0].Value == (lines[0].EffectiveAddress.ValueSize == 4 ? ReadRam(Counter) : (ReadRam(Counter) >> 16)), "disassembly with values: " + Hex((uint32_t)lines[0].EffectiveAddress.Address) + " = " + HexUtilities::ToHex32(lines[0].Value));
		cfg.ShowMemoryValues = false;

		//Labels, and instructions in lower case (not the labels)
		LabelManager* labels = _debugger->GetLabelManager();
		labels->SetLabel(Counter, _target.WorkRam, "MyCounter", "");
		labels->SetLabel(Get(Function), _target.ProgramRom, "MyFunction", "");
		labels->SetLabel(GetSound(SoundFunction), _target.SoundProgram, "MySound", "");
		cfg.UseLowerCaseDisassembly = true;
		expectLines(GetLines(Main, Get(StoreCounter), 12), { Hex(Get(StoreCounter)) + " move.l d4,(MyCounter).l" });
		cfg.UseLowerCaseDisassembly = false;
		expectLines(GetLines(Main, Get(CallFunction), 12), { Hex(Get(CallFunction)) + " BSR.W MyFunction" });
		expectLines(GetLines(Sound, GetSound(SoundCall), 12), { Hex(GetSound(SoundCall)) + " CALL MySound" });

		//Names of the registers: in the processor's memory (see DefaultLabelHelper.cs)
		DisassemblySearchOptions labelSearch = {};
		labels->SetLabel(_target.SwitchesAddress, _target.MainMemory, "MY_SWITCHES", "");
		labels->SetLabel(_target.SoundCommand, _target.SoundMemory, "MY_COMMAND", "");
		Expect(_debugger->GetDisassemblySearch()->SearchDisassembly(Sound, "(my_command)", 0, labelSearch) > 0, "name of a register in the Z80's program");
		Expect(_debugger->GetDisassemblySearch()->SearchDisassembly(Main, "(my_switches).l", 0, labelSearch) > 0, "name of a register in the disassembly");
		labels->ClearLabels();
		Done("disassembly");

		//The debugger's window shows what comes next in the memory map until it is full
		constexpr uint32_t lineCount = 60;
		lines.resize(lineCount);
		Disassembler* disassembler = _debugger->GetDisassembler();
		for(CpuType cpu : { Main, Sound }) {
			uint32_t mapSize = _debugger->GetMemoryDumper()->GetMemorySize(DebugUtilities::GetCpuMemoryType(cpu));
			std::set<uint32_t> addresses = { 0, 2, mapSize / 2, mapSize - 2, GetPc(cpu) };
			for(int i = 0; i < DebugUtilities::GetMemoryTypeCount(); i++) {
				uint32_t size = _debugger->GetMemoryDumper()->GetMemorySize((MemoryType)i);
				if(DebugUtilities::IsRelativeMemory((MemoryType)i) || size == 0) {
					continue;
				}
				for(uint32_t offset : { 0u, size / 2, size - 2 }) {
					AddressInfo info = _debugger->GetRelativeAddress({ (int32_t)offset, (MemoryType)i }, cpu);
					if(info.Address >= 0) {
						addresses.insert(info.Address);
						addresses.insert(info.Address >= 0x100 ? info.Address - 0x100 : 0);
					}
				}
			}
			for(int option = 0; option < 4; option++) {
				cfg.ShowUnidentifiedData = option == 1;
				cfg.DisassembleUnidentifiedData = option >= 2;
				cfg.ShowJumpLabels = option == 3;
				for(uint32_t addr : addresses) {
					string name = Hex(addr) + ", options " + std::to_string(option);
					uint32_t count = disassembler->GetDisassemblyOutput(cpu, addr, lines.data(), lineCount);
					Expect(count > 0 && (count == lineCount || lines[count - 1].Address >= (int32_t)(mapSize - 0x10000)), "lines at " + name + ": " + std::to_string(count));
					for(uint32_t i = 1; i < count; i++) {
						Expect(lines[i].Address >= lines[i - 1].Address, "order of the lines at " + name);
					}
					int32_t next = disassembler->GetDisassemblyRowAddress(cpu, addr, 20);
					int32_t previous = disassembler->GetDisassemblyRowAddress(cpu, addr, -20);
					//(At the end, the address can be in the middle of an instruction)
					Expect((next > (int32_t)addr || (addr >= mapSize - 0x10000 && next > (int32_t)addr - 10)) && next < (int32_t)mapSize, "20 lines after " + name + ": " + Hex(next));
					Expect(previous <= (int32_t)addr && previous >= 0 && (previous < (int32_t)addr || addr == 0), "20 lines before " + name + ": " + Hex(previous));
				}
			}
			cfg.ShowUnidentifiedData = false;
			cfg.DisassembleUnidentifiedData = false;
			cfg.ShowJumpLabels = false;
		}
		Done("disassembly of the complete memory map");

		DisassemblySearch* search = _debugger->GetDisassemblySearch();
		DisassemblySearchOptions options = {};
		int32_t trap = search->SearchDisassembly(Main, "trap", 0, options);
		Expect(trap == (int32_t)Get(CallTrap), "search: " + Hex(trap) + ", expected " + Hex(Get(CallTrap)));
		int32_t block = search->SearchDisassembly(Sound, "ldir", 0, options);
		Expect(block == (int32_t)GetSound(Block), "search in the Z80's program: " + Hex(block));
		auto start = std::chrono::steady_clock::now();
		Expect(search->SearchDisassembly(Main, "this text is nowhere", 0, options) == -1, "search of a text that is nowhere");
		double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		Expect(seconds < 3, "search of the complete memory map: " + std::to_string(seconds) + " s");
		Done("search in the disassembly");
	}

	void CheckScripts()
	{
		//The script's window doesn't open the debugger's ones
		_target.OpenWindows(false);
		string script = "local call, soundCall = " + std::to_string(Get(CallFunction)) + ", " + std::to_string(GetSound(SoundCall)) + "\nlocal value = " + std::to_string(GetSoundRam()) +
			"\nlocal cpu, soundCpu = '" + _target.ScriptCpuNames[0] + "', '" + _target.ScriptCpuNames[1] + "'\nlocal register = '" + _target.ScriptRegister + "'\nlocal mainMemory, soundMemory, workRam = '" + _target.ScriptMemoryNames[0] + "', '" + _target.ScriptMemoryNames[1] + "', '" + _target.ScriptMemoryNames[2] + "'" + R"lua(
			local loops, sound, writes, reads = 0, 0, 0, 0
			emu.addMemoryCallback(function() loops = loops + 1 end, emu.callbackType.exec, call, call, emu.cpuType[cpu], emu.memType[mainMemory])
			emu.addMemoryCallback(function() sound = sound + 1 end, emu.callbackType.exec, soundCall, soundCall, emu.cpuType[soundCpu], emu.memType[soundMemory])
			emu.addMemoryCallback(function(address, value) writes = writes + 1 end, emu.callbackType.write, 0x8000, 0x8000, emu.cpuType[cpu], emu.memType[workRam])
			emu.addMemoryCallback(function(address, value) reads = reads + 1 end, emu.callbackType.read, 0xFF8000, 0xFF8000, emu.cpuType[cpu], emu.memType[mainMemory])

			local frames, start, startSound = 0, 0, 0
			local read = function(offset) return emu.read32(offset, emu.memType[workRam]) end
			local readSound = function() return emu.read16(value, emu.memType[soundMemory]) end
			emu.addEventCallback(function()
				frames = frames + 1
				if frames == 2 then
					loops, sound, writes, reads = 0, 0, 0, 0
					start, startSound = read(0x8000), readSound()
				elseif frames == 8 then
					local state = emu.getState()
					local near = function(a, b) return math.abs(a - b) <= 1 end
					local count = read(0x8000) - start
					local ok = count > 100 and near(loops, count) and near(writes, count) and near(reads, count) and near(sound, (readSound() - startSound) & 0xFFFF)
					local size = emu.getScreenSize()
					emu.log(string.format("RESULT %s %08X %dx%d", tostring(ok), state[register], size.width, size.height) .. string.format(" (%d %d %d %d %d)", count, loops, sound, writes, reads))
				end
			end, emu.eventType.endFrame)
		)lua";

		int id = _debugger->GetScriptManager()->LoadScript("test.lua", "", script, -1);
		string log;
		_debugger->Run();
		WaitFor([&]() {
			log = _debugger->GetScriptManager()->GetScriptLog(id);
			return log.find("RESULT") != string::npos || log.find("rror") != string::npos;
		});
		_debugger->GetScriptManager()->RemoveScript(id);
		Expect(log.find("RESULT true") != string::npos && log.find(_target.ScreenSize) != string::npos, "script: " + log);
		_target.OpenWindows(true);
		Done("Lua script");
	}

public:
	DebuggerChecker(DebuggerTarget target, std::function<void(string, bool)> check) : _target(target), _check(check), _emu(target.Emu), Main(target.Main), Sound(target.Sound) {}

	//The game has to run in its own thread
	void Run()
	{
		_emu->InitDebugger();
		_target.OpenWindows(true);
		_debugger = _emu->InternalGetDebugger();
		Expect(WaitFor([&]() { return ReadRam(Counter) > 500 && ReadSound(GetSoundRam()) > 50; }), "the program doesn't run");

		CheckSteps();
		CheckSoundSteps();
		CheckMemoryBreakpoints();
		CheckTimeSteps();
		CheckStepsWithWindows();
		CheckChanges();
		CheckStates();
		CheckStepBack();
		CheckTraceLogger();
		CheckDisassembly();
		CheckScripts();

		_debugger->Run();
		_emu->StopDebugger();
		uint32_t frame = _emu->GetFrameCount();
		Expect(WaitFor([&]() { return _emu->GetFrameCount() > frame + 5; }), "the game doesn't go on");
		_emu->Stop(false);
		Done("closed");
	}
};
