//Uses the debugger like the application's windows do, while debug.elf (tests/Dreamcast/src/debug.s) runs in its own thread

#pragma once
#include "Debugger/Breakpoint.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/Disassembler.h"
#include "Debugger/DisassemblySearch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/ITraceLogger.h"
#include "Debugger/LabelManager.h"
#include "Debugger/ScriptManager.h"
#include "Dreamcast/Debugger/Sh4DisUtils.h"
#include "MD/Debugger/Sh2DisUtils.h"

class DebuggerChecker
{
private:
	//The program writes the addresses of these labels in the work RAM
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
		CallRecursive,
		AfterCallRecursive,
		StoreFloat,
		StorePair,
		LoadPair,
		FlushQueue,
		CallRepeated,
		AfterCallRepeated,
		Function,
		CallSub,
		AfterCallSub,
		SubFunction,
		StackFunction,
		RecursiveFunction,
		CallSelf,
		AfterCallSelf,
		HandleTrap,
		HandleInterrupt,
		HandleVblank,
		HandleTimer
	};

	//Program of the ARM7
	static constexpr uint32_t SoundLoop = 0x140;
	static constexpr uint32_t SoundStore = 0x148;
	static constexpr uint32_t SoundCall = 0x14C;
	static constexpr uint32_t AfterSoundCall = 0x150;
	static constexpr uint32_t SoundFunction = 0x180;
	static constexpr uint32_t SoundInterrupt = 0x1C;

	//Data of the program in the work RAM
	static constexpr uint32_t Counter = 0x230000;
	static constexpr uint32_t TimerPeriod = 0x230018;
	static constexpr uint32_t Base = 0x0C000000;

	static constexpr CpuType Main = CpuType::DreamcastSh4;
	static constexpr CpuType Sound = CpuType::DreamcastArm7;

	std::function<void(string, bool)> _check;
	TestConsole _test;
	Debugger* _debugger = nullptr;
	bool _ok = true;

	template<typename T>
	static bool WaitFor(T condition)
	{
		for(int i = 0; i < 60000; i++) {
			if(condition()) {
				return true;
			}
			std::this_thread::sleep_for(std::chrono::microseconds(500));
		}
		return false;
	}

	uint32_t ReadRam(uint32_t offset) { return _test.Read32(MemoryType::DreamcastWorkRam, offset); }
	void WriteRam(uint32_t offset, uint32_t value)
	{
		for(int i = 0; i < 4; i++) {
			_debugger->GetMemoryDumper()->SetMemoryValue(MemoryType::DreamcastWorkRam, offset + i, (uint8_t)(value >> (i * 8)));
		}
	}

	uint32_t Get(Label label) { return _test.GetResult(32 + label); }

	uint32_t GetPc(CpuType cpu) { return _debugger->GetProgramCounter(cpu, true); }
	DreamcastSh4State GetState() { return _test.Console->GetSh4State(); }
	DreamcastArm7State GetSoundState() { return _test.Console->GetArm7State(); }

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
		Expect(actual == pc, message + ": at " + HexUtilities::ToHex32(actual) + ", expected " + HexUtilities::ToHex32(pc));
	}

	void Done(string name)
	{
		_check("debugger: " + name, _ok);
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

	//Runs until this instruction, with the breakpoints that are already there
	void RunUntil(uint32_t pc)
	{
		for(int i = 0; i < 50; i++) {
			_debugger->Run();
			if(!WaitForBreak() || GetPc(Main) == pc) {
				return;
			}
		}
		Expect(false, "not stopped at " + HexUtilities::ToHex32(pc));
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
		ExpectPc(Main, Get(CallFunction) + 2, "delay slot of JSR");
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(Function), "step into JSR");
		Expect(GetState().R[0] == 5 && (GetState().PR & 0x1FFFFFFF) == Get(AfterCallFunction), "registers in the function");
		RunTo(Main, Get(SubFunction));

		vector<StackFrameInfo> frames = GetCallstack(Main);
		size_t count = frames.size();
		Expect(count >= 2 && IsFrame(frames[count - 1], Get(CallSub), Get(SubFunction), Get(AfterCallSub)), "call stack: last function");
		Expect(count >= 2 && IsFrame(frames[count - 2], Get(CallFunction), Get(Function), Get(AfterCallFunction)), "call stack: first function");

		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallSub), "step out");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallFunction), "step out twice");
		Expect(GetCallstack(Main).size() == count - 2, "call stack: size after the functions");
		Expect(GetState().R[0] == 16, "result of the function");
		Done("steps in functions");

		RunTo(Main, Get(CallFunction));
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallFunction), "step over JSR");
		RunTo(Main, Get(CallFunction) + 2);
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallFunction), "step over from the delay slot");
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(CallStack), "step");
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallStack), "step over a call that puts its argument on the stack");
		Expect(GetState().R[2] == GetState().R[4] + 2, "result of this function");
		RunTo(Main, Get(CallStack));
		Step(Main, 2, StepType::Step);
		ExpectPc(Main, Get(StackFunction), "step into BSR");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallStack), "step out of this function");
		Done("steps over calls");

		//A function that calls itself: the end of the call in the first level isn't the end of the calls in the next ones
		RunTo(Main, Get(CallRecursive));
		count = GetCallstack(Main).size();
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallRecursive), "step over the first call");
		Expect(GetState().R[2] == 15 && GetCallstack(Main).size() == count, "result of the first call");
		RunTo(Main, Get(CallSelf));
		uint32_t sp = GetState().R[15];
		Step(Main, 1, StepType::StepOver);
		ExpectPc(Main, Get(AfterCallSelf), "step over the second call");
		Expect(GetState().R[15] == sp && GetState().R[2] == 15, "level after the second call");
		RunTo(Main, Get(CallRecursive));
		for(int i = 0; i < 3; i++) {
			RunTo(Main, Get(CallSelf));
		}
		sp = GetState().R[15];
		Expect(GetCallstack(Main).size() == count + 3, "size of the call stack in the third level: " + std::to_string(GetCallstack(Main).size()));
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallSelf), "step out of the third level");
		Expect(GetState().R[15] == sp + 4, "second level");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallSelf), "step out of the second level");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallRecursive), "step out of the first level");
		Done("function that calls itself");

		RunTo(Main, Get(CallTrap));
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(HandleTrap), "step into TRAPA");
		frames = GetCallstack(Main);
		Expect(frames.size() > 0 && IsFrame(frames.back(), Get(AfterCallTrap), Get(HandleTrap), Get(AfterCallTrap)), "call stack in TRAPA");
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, Get(AfterCallTrap), "step out of TRAPA");
		Expect(GetState().R[10] == 1, "result of TRAPA");

		RunTo(Main, Get(HandleVblank));
		frames = GetCallstack(Main);
		Expect(frames.size() > 0 && frames.back().Flags == StackFrameFlags::Irq && frames.back().Target == Get(HandleInterrupt), "call stack: interrupt");
		uint32_t returnAddress = frames.empty() ? 0 : frames.back().Return;
		Step(Main, 1, StepType::StepOut);
		ExpectPc(Main, returnAddress, "step out of the interrupt");
		_debugger->Step(Main, 1, StepType::RunToIrq);
		WaitForBreak();
		Expect(GetPc(Main) == Get(HandleInterrupt) || GetPc(Main) == Get(HandleTrap), "run to the interrupt: " + HexUtilities::ToHex32(GetPc(Main)));
		Done("exceptions and interrupts");

		RunTo(Sound, SoundCall);
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, SoundFunction, "step into BL");
		frames = GetCallstack(Sound);
		Expect(frames.size() > 0 && IsFrame(frames.back(), SoundCall, SoundFunction, AfterSoundCall), "call stack");
		Step(Sound, 1, StepType::StepOut);
		ExpectPc(Sound, AfterSoundCall, "step out");
		RunTo(Sound, SoundCall);
		Step(Sound, 1, StepType::StepOver);
		ExpectPc(Sound, AfterSoundCall, "step over BL");
		_debugger->Step(Sound, 1, StepType::RunToIrq);
		WaitForBreak();
		ExpectPc(Sound, SoundInterrupt, "run to the interrupt");
		frames = GetCallstack(Sound);
		returnAddress = frames.empty() ? 0 : frames.back().Return;
		Expect(frames.size() > 0 && frames.back().Flags == StackFrameFlags::Irq, "call stack: interrupt");
		Step(Sound, 1, StepType::StepOut);
		ExpectPc(Sound, returnAddress, "step out of the interrupt");
		Done("ARM7, steps");
	}

	void CheckInterruptedCalls()
	{
		//Find an interrupt between the delay slot of a call and the first instruction of the function
		RunTo(Main, Get(Loop));
		size_t count = GetCallstack(Main).size();
		uint32_t period = 97;
		WriteRam(TimerPeriod, period);
		bool found = false;
		SetBreakpoints({ CreateBreakpoint(Main, BreakpointTypeFlags::Execute, MemoryType::DreamcastSh4Memory, Get(HandleTimer), Get(HandleTimer)) });
		vector<StackFrameInfo> frames;
		int interrupts = 0;
		for(; interrupts < 3000 && !found; interrupts++) {
			_debugger->Run();
			if(!WaitForBreak()) {
				break;
			}
			if(interrupts % 50 == 49) {
				WriteRam(TimerPeriod, ++period);
			}
			frames = GetCallstack(Main);
			found = !frames.empty() && frames.back().Flags == StackFrameFlags::Irq && frames.back().Return == Get(SubFunction);
		}
		SetBreakpoints({});
		if(found) {
			Expect(frames.size() >= 2 && IsFrame(frames[frames.size() - 2], Get(CallSub), Get(SubFunction), Get(AfterCallSub)), "call stack: function before the interrupt");
			Step(Main, 1, StepType::StepOut);
			ExpectPc(Main, Get(SubFunction), "step out of the interrupt");
			Step(Main, 1, StepType::StepOut);
			ExpectPc(Main, Get(AfterCallSub), "step out of the function");
		} else {
			//(The engine only looks for interrupts at the end of a block)
			std::cout << "     no interrupt at the start of the function (" << interrupts << " interrupts)\n";
		}
		WriteRam(TimerPeriod, 0);
		RunTo(Main, Get(Loop));
		RunTo(Main, Get(Loop));
		Expect(GetCallstack(Main).size() == count, "size of the call stack: " + std::to_string(GetCallstack(Main).size()) + ", expected " + std::to_string(count));
		Done("interrupt between a call and its function");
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
			uint32_t Pc; //0: anywhere
			MemoryOperationType Operation;
			uint32_t OperationAddress;
		};
		constexpr MemoryType map = MemoryType::DreamcastSh4Memory;
		constexpr BreakpointTypeFlags read = BreakpointTypeFlags::Read;
		constexpr BreakpointTypeFlags write = BreakpointTypeFlags::Write;
		vector<Case> cases = {
			{ "write in the work RAM", Main, write, map, Base + Counter, Get(StoreCounter), MemoryOperationType::Write, Base + Counter },
			{ "read in the work RAM, last byte of a value", Main, read, map, Base + Counter + 3, Get(LoadCounter), MemoryOperationType::Read, Base + Counter },
			{ "write in the work RAM (memory type)", Main, write, MemoryType::DreamcastWorkRam, Counter, Get(StoreCounter), MemoryOperationType::Write, Base + Counter },
			{ "floating point", Main, write, map, Base + Counter + 0x20, Get(StoreFloat), MemoryOperationType::Write, Base + Counter + 0x20 },
			{ "second half of a pair", Main, write, map, Base + Counter + 0x36, Get(StorePair), MemoryOperationType::Write, Base + Counter + 0x34 },
			{ "read of a pair", Main, read, map, Base + Counter + 0x30, Get(LoadPair), MemoryOperationType::Read, Base + Counter + 0x30 },
			{ "store queue", Main, write, MemoryType::DreamcastWorkRam, Counter + 0x11E, Get(FlushQueue), MemoryOperationType::Write, Base + Counter + 0x11C },
			{ "argument on the stack, in a delay slot", Main, write, map, (GetState().R[15] & 0x1FFFFFFF) - 4, 0, MemoryOperationType::Write, (GetState().R[15] & 0x1FFFFFFF) - 4 },
			{ "register of the graphics chip", Main, write, map, 0x005F6900, Get(HandleVblank) + 4, MemoryOperationType::Write, 0x005F6900 },
			{ "other address of the same memory", Main, write, map, Base + Counter + 0x02000000, Get(StoreCounter), MemoryOperationType::Write, Base + Counter },
			{ "register of the processor", Main, read, map, 0xFF000028, Get(HandleInterrupt) + 2, MemoryOperationType::Read, 0xFF000028 },
			{ "write of the ARM7", Sound, write, MemoryType::DreamcastArm7Memory, 0x1000, SoundStore, MemoryOperationType::Write, 0x1000 },
			{ "other address of the ARM7's memory", Sound, write, MemoryType::DreamcastArm7Memory, 0x401000, SoundStore, MemoryOperationType::Write, 0x1000 },
			{ "read of the ARM7 (memory type)", Sound, read, MemoryType::DreamcastSoundRam, 0x1001, SoundFunction, MemoryOperationType::Read, 0x1000 },
			{ "register of the sound chip", Sound, write, MemoryType::DreamcastArm7Memory, 0x802D04, 0, MemoryOperationType::Write, 0x802D04 },
		};

		for(Case& test : cases) {
			if(test.Cpu == Main && test.Pc == Get(LoadCounter)) {
				//The counter is read at two places
				RunTo(Main, Get(StoreCounter));
			} else if(test.Cpu == Sound && test.Type == read) {
				RunTo(Sound, SoundCall);
			}
			RunTo(CreateBreakpoint(test.Cpu, test.Type, test.MemType, test.Address, test.Address));
			if(test.Pc) {
				ExpectPc(test.Cpu, test.Pc, test.Name);
			}
			MemoryOperationInfo operation = _debugger->GetInstructionProgress(test.Cpu).LastMemOperation;
			Expect(operation.Type == test.Operation, string(test.Name) + ": type of access " + std::to_string((int)operation.Type));
			Expect(operation.Address == test.OperationAddress, string(test.Name) + ": address " + HexUtilities::ToHex32(operation.Address));
		}
		Done("breakpoints on memory accesses");

		//Several addresses: each access is found, in the order of the program
		SetBreakpoints({
			CreateBreakpoint(Main, (BreakpointTypeFlags)((int)BreakpointTypeFlags::Read | (int)BreakpointTypeFlags::Write), map, Base + Counter, Base + Counter + 0x40),
			CreateBreakpoint(Main, BreakpointTypeFlags::Execute, map, Get(CallSub), Get(CallSub)),
		});
		RunUntil(Get(StoreCounter));
		uint32_t expected[] = { Get(LoadCounter), Get(CallSub), Get(AfterCallFunction), Get(AfterCallRecursive), Get(StoreFloat), Get(StorePair), Get(LoadPair) };
		for(uint32_t pc : expected) {
			_debugger->Run();
			WaitForBreak();
			for(int i = 0; i < 3 && GetPc(Main) >= Get(HandleInterrupt); i++) {
				//(The interrupt changes the number of frames)
				_debugger->Run();
				WaitForBreak();
			}
			ExpectPc(Main, pc, "list of accesses");
			if(pc == Get(StorePair) || pc == Get(LoadPair)) {
				//Two halves
				_debugger->Run();
				WaitForBreak();
				ExpectPc(Main, pc, "list of accesses, second half");
			}
		}
		SetBreakpoints({});
		Done("all the accesses of an address range");

		//The value is the number of loops
		uint32_t value = ReadRam(Counter) + 5;
		RunTo(CreateBreakpoint(Main, write, map, Base + Counter, Base + Counter, "value == " + std::to_string(value)));
		ExpectPc(Main, Get(StoreCounter), "value of a write");
		Expect(GetState().R[4] == value, "value of R4");
		value += 5;
		RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Execute, map, Get(CallFunction), Get(CallFunction), "r4 == " + std::to_string(value)));
		ExpectPc(Main, Get(CallFunction), "value of a register");
		Expect(GetState().R[4] == value, "value of R4");
		value += 3;
		RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Execute, map, Get(SubFunction), Get(SubFunction), "[$" + HexUtilities::ToHex32(Base + Counter) + "] == " + std::to_string(value & 0xFF) + " && (pr & $1FFFFFFF) == $" + HexUtilities::ToHex32(Get(AfterCallSub))));
		Expect((GetState().R[4] & 0xFF) == (value & 0xFF), "value in the memory");
		//The user can also use the addresses of the game, which are the ones that the application shows
		value += 3;
		string game = HexUtilities::ToHex32(Base + Counter + 0x80000000);
		RunTo(CreateBreakpoint(Main, write, map, Base + Counter, Base + Counter + 3, "address == $" + game + " && value == " + std::to_string(value) + " && [$" + game + "] == [r8]"));
		ExpectPc(Main, Get(StoreCounter), "address of the game");
		Expect(GetState().R[4] == value, "address of the game: value");
		EvalResultType type;
		int64_t counter = ReadRam(Counter);
		Expect(_debugger->EvaluateExpression("[$" + game + "]", Main, type, false) == (counter & 0xFF) && type == EvalResultType::Numeric, "[address]");
		Expect(_debugger->EvaluateExpression("{$" + game + "}", Main, type, false) == (counter & 0xFFFF), "{address}");
		Expect(_debugger->EvaluateExpression("{r8 + $20000000}", Main, type, false) == (counter & 0xFFFF), "{register}");
		Expect(_debugger->EvaluateExpression(":$" + game, Main, type, false) == Counter, ":address");
		value = _test.Read32(MemoryType::DreamcastSoundRam, 0x1000) + 3;
		RunTo(CreateBreakpoint(Sound, BreakpointTypeFlags::Execute, MemoryType::DreamcastArm7Memory, AfterSoundCall, AfterSoundCall, "r0 == " + std::to_string(value + 6)));
		Expect(_test.Read32(MemoryType::DreamcastSoundRam, 0x1000) == value + 3, "value of R0");
		Done("breakpoints with a condition");
	}

	struct Position
	{
		uint32_t Pc[2];
		uint32_t R[16];
		uint32_t Bank[8];
		uint32_t Special[13];
		uint32_t Float[32];
		uint32_t Sound[18];
		uint64_t Cycles[2];
		uint32_t Scanline;
		uint32_t Cycle;

		bool operator==(const Position& other) const { return memcmp(this, &other, sizeof(Position)) == 0; }
	};

	Position GetPosition()
	{
		Position position;
		memset(&position, 0, sizeof(position));
		DreamcastState console = _test.Console->GetState();
		DreamcastSh4State& state = console.Cpu;
		position.Pc[0] = state.PC;
		position.Pc[1] = console.SoundCpu.R[15];
		memcpy(position.R, state.R, sizeof(state.R));
		memcpy(position.Bank, state.Bank, sizeof(state.Bank));
		uint32_t special[] = { state.PR, state.GBR, state.VBR, state.MACH, state.MACL, state.SR, state.SSR, state.SPC, state.SGR, state.DBR, state.FPUL, state.FPSCR };
		memcpy(position.Special, special, sizeof(special));
		memcpy(position.Float, state.FR, sizeof(state.FR));
		memcpy(position.Float + 16, state.XF, sizeof(state.XF));
		memcpy(position.Sound, console.SoundCpu.R, sizeof(console.SoundCpu.R));
		position.Sound[16] = console.SoundCpu.CPSR;
		position.Sound[17] = console.SoundCpu.SPSR;
		position.Cycles[0] = state.CycleCount;
		position.Cycles[1] = console.SoundCpu.CycleCount;
		position.Scanline = console.Ppu.Scanline;
		position.Cycle = console.Ppu.Cycle;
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
		const char* names[2] = { "main", "ARM7" };
		for(int i = 0; i < 2; i++) {
			add(string(names[i]) + " PC", actual.Pc[i], expected.Pc[i]);
			add(string(names[i]) + " cycles", actual.Cycles[i], expected.Cycles[i]);
		}
		for(int i = 0; i < 16; i++) {
			add("R" + std::to_string(i), actual.R[i], expected.R[i]);
		}
		for(int i = 0; i < 8; i++) {
			add("bank R" + std::to_string(i), actual.Bank[i], expected.Bank[i]);
		}
		const char* special[12] = { "PR", "GBR", "VBR", "MACH", "MACL", "SR", "SSR", "SPC", "SGR", "DBR", "FPUL", "FPSCR" };
		for(int i = 0; i < 12; i++) {
			add(special[i], actual.Special[i], expected.Special[i]);
		}
		for(int i = 0; i < 32; i++) {
			add((i < 16 ? "FR" : "XF") + std::to_string(i & 15), actual.Float[i], expected.Float[i]);
		}
		for(int i = 0; i < 18; i++) {
			add("ARM7 " + (i >= 16 ? string(i == 16 ? "CPSR" : "SPSR") : "R" + std::to_string(i)), actual.Sound[i], expected.Sound[i]);
		}
		add("line", actual.Scanline, expected.Scanline);
		add("dot", actual.Cycle, expected.Cycle);
		return text;
	}

	void ExpectPosition(const Position& actual, const Position& expected, string message)
	{
		Expect(actual == expected, message + ": " + GetDifferences(actual, expected));
	}

	void CheckTimeSteps()
	{
		RunTo(Main, Get(CallFunction));
		uint32_t frame = _test.Emu.GetFrameCount();
		Step(Main, 1, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_test.Emu.GetFrameCount() == frame + 1, "one frame");
		Step(Main, 3, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_test.Emu.GetFrameCount() == frame + 4, "three frames");

		RunTo(Main, Get(CallFunction));
		uint64_t clock = GetPosition().Cycles[0];
		uint32_t line = GetPosition().Scanline;
		uint32_t dot = GetPosition().Cycle;
		uint32_t clocksPerLine = _test.Console->GetClocksPerLine();
		Step(Main, 1, StepType::PpuScanline, BreakSource::PpuStep);
		uint64_t clocks = GetPosition().Cycles[0] - clock;
		Expect(clocks >= clocksPerLine && clocks < clocksPerLine + 100, "one line: " + std::to_string(clocks) + " clocks");
		uint32_t newLine = GetPosition().Scanline;
		Expect(newLine == (line + 1) % 525 && std::abs((int)GetPosition().Cycle - (int)dot) < 20, "line " + std::to_string(newLine) + " after line " + std::to_string(line));
		for(int target : { 100, 100, 224, 0 }) {
			frame = _test.Emu.GetFrameCount();
			Step(Main, target, StepType::SpecificScanline, BreakSource::PpuStep);
			Position position = GetPosition();
			Expect(position.Scanline == (uint32_t)target && position.Cycle < 80, "line " + std::to_string(target) + ": " + std::to_string(position.Scanline) + ", " + std::to_string(position.Cycle));
		}

		_debugger->PauseOnNextFrame();
		WaitForBreak();
		frame = _test.Emu.GetFrameCount();
		_debugger->PauseOnNextFrame();
		WaitForBreak();
		Expect(_test.Emu.GetFrameCount() == frame + 1, "run a single frame");
		Done("frame and line steps");
	}

	void CheckChanges()
	{
		//Registers
		RunTo(Main, Get(Function));
		DreamcastSh4State state = GetState();
		state.R[0] = 1000;
		state.MACL = 0x12345678;
		state.FR[7] = 0x3FC00000;
		state.SR ^= 1;
		uint32_t sr = state.SR;
		_debugger->SetCpuState(state, Main);
		Expect(GetState().R[0] == 1000 && GetState().MACL == 0x12345678 && GetState().SR == sr && GetState().FR[7] == 0x3FC00000 && GetPc(Main) == Get(Function), "registers");
		RunTo(Main, Get(AfterCallSub));
		Expect(GetState().R[0] == 1011, "result with another value");

		//Sound processor: registers, flags, and what stops the interrupts
		RunTo(Sound, SoundCall);
		DreamcastArm7State sound = GetSoundState();
		DreamcastArm7State before = sound;
		sound.R[9] = 0x1234;
		sound.CPSR ^= 0x900000C0;
		_debugger->SetCpuState(sound, Sound);
		Expect(GetSoundState().R[9] == 0x1234 && GetSoundState().CPSR == sound.CPSR && GetPc(Sound) == SoundCall, "registers of the sound processor");
		_debugger->SetCpuState(before, Sound);
		Expect(GetSoundState().CPSR == before.CPSR, "registers of the sound processor, again");

		//Next instruction
		RunTo(Main, Get(Loop));
		_debugger->SetProgramCounter(Main, Get(CallSub));
		ExpectPc(Main, Get(CallSub), "next instruction");
		Step(Main, 2, StepType::Step);
		ExpectPc(Main, Get(SubFunction), "after the next instruction");
		RunTo(Main, Get(AfterCallSub));
		_debugger->SetProgramCounter(Main, Get(Loop) | 0x80000000);
		ExpectPc(Main, Get(Loop), "next instruction, address of the processor");
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, Get(Loop) + 2, "after this instruction");

		//(Not in a delay slot: the jump is already half done)
		Expect(_debugger->GetDebuggerFeatures(Main).ChangeProgramCounter, "next instruction can be changed");
		RunTo(Main, Get(CallFunction) + 2);
		Expect(!_debugger->GetDebuggerFeatures(Main).ChangeProgramCounter, "next instruction can't be changed in a delay slot");
		RunTo(Main, Get(Loop));
		Done("changing registers and the next instruction");
	}

	void CheckCodeChanges()
	{
		//"add #1,r0" in the function is replaced while the processor is stopped just before it, or before the instruction before
		uint32_t addr = Get(SubFunction) + 2;
		uint32_t offset = addr - Base;
		for(uint32_t stop : { addr, addr - 2, Get(CallSub), Get(Loop) }) {
			RunTo(Main, Get(CallFunction));
			RunTo(Main, stop);
			_debugger->GetMemoryDumper()->SetMemoryValue(MemoryType::DreamcastWorkRam, offset, 0x20);
			uint32_t value = GetState().R[0];
			if(stop == Get(Loop)) {
				RunTo(Main, addr);
				value = GetState().R[0];
			}
			RunTo(Main, Get(AfterCallSub));
			Expect(GetState().R[0] == value + 0x20, "new instruction: " + std::to_string(GetState().R[0] - value));
			_debugger->GetMemoryDumper()->SetMemoryValue(MemoryType::DreamcastWorkRam, offset, 0x01);
			RunTo(Main, addr);
			value = GetState().R[0];
			RunTo(Main, Get(AfterCallSub));
			Expect(GetState().R[0] == value + 1, "old instruction");
		}

		//Registers of the sound processor
		RunTo(Sound, AfterSoundCall);
		DreamcastArm7State sound = GetSoundState();
		sound.R[0] = 0x1234;
		_debugger->SetCpuState(sound, Sound);
		Step(Sound, 1, StepType::Step);
		Expect(_test.Read32(MemoryType::DreamcastSoundRam, 0x1004) == 0x1234, "register of the ARM7");
		_debugger->SetProgramCounter(Sound, SoundFunction);
		ExpectPc(Sound, SoundFunction, "next instruction of the ARM7");
		_debugger->SetProgramCounter(Sound, SoundLoop);
		Step(Sound, 1, StepType::Step);
		ExpectPc(Sound, SoundLoop + 4, "after the next instruction of the ARM7");
		Done("changing the program and the other processor");
	}

	vector<Position> RecordSteps(bool useSound)
	{
		vector<Position> positions;
		for(int i = 0; i < 60; i++) {
			Step(i % 20 == 19 && useSound ? Sound : Main, 1 + i % 5, StepType::Step);
			positions.push_back(GetPosition());
		}
		for(int i = 0; i < 3; i++) {
			Step(Main, 1, StepType::PpuFrame);
			positions.push_back(GetPosition());
		}
		return positions;
	}

	void ExpectSame(const vector<Position>& actual, const vector<Position>& expected)
	{
		for(size_t i = 0; i < expected.size(); i++) {
			if(!(actual[i] == expected[i])) {
				ExpectPosition(actual[i], expected[i], "step " + std::to_string(i));
				break;
			}
		}
	}

	bool LoadState(stringstream& saved)
	{
		auto lock = _test.Emu.AcquireLock();
		saved.clear();
		saved.seekg(0);
		return _test.Emu.GetSaveStateManager()->LoadState(saved);
	}

	void CheckStates()
	{
		//The processors run the same instructions after loading a state that was saved in the middle of a frame
		for(uint32_t address : { Get(CallSub), Get(CallSub) + 2, Get(SubFunction), Get(HandleVblank), Get(CallTrap) }) {
			RunTo(Main, address);
			stringstream saved;
			_test.Emu.GetSaveStateManager()->SaveState(saved);
			Position start = GetPosition();
			Expect((start.Pc[0] & 0x1FFFFFFF) == address, "position after saving the state");
			//(In a delay slot, the state is the one before the jump)
			bool isDelaySlot = address == Get(CallSub) + 2;
			if(isDelaySlot) {
				Expect(LoadState(saved), "state loaded");
				WaitForBreak();
				start = GetPosition();
				ExpectPc(Main, address - 2, "jump before the delay slot");
			}

			vector<Position> positions = RecordSteps(true);
			uint32_t memory = GetRamChecksum(_test);
			for(int i = 0; i < 2; i++) {
				if(i == 1) {
					//Load it while the console is stopped at the end of a frame, then in the middle of a frame
					RunTo(Main, Get(Function));
				}
				Expect(LoadState(saved), "state loaded");
				WaitForBreak();
				ExpectPosition(GetPosition(), start, "position after loading the state");
				ExpectSame(RecordSteps(true), positions);
				Expect(GetRamChecksum(_test) == memory, "memory after 3 frames");
			}
		}
		Done("states saved in the middle of a frame");

		//Loaded while the debugger is stopped in the middle of an instruction, or in the sound processor
		RunTo(Main, Get(CallSub));
		stringstream saved;
		_test.Emu.GetSaveStateManager()->SaveState(saved);
		Position start = GetPosition();
		vector<Position> positions = RecordSteps(false);
		for(int i = 0; i < 2; i++) {
			if(i == 0) {
				RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Write, MemoryType::DreamcastWorkRam, Counter, Counter));
			} else {
				RunTo(Sound, SoundFunction);
			}
			Expect(LoadState(saved), "state loaded");
			WaitForBreak();
			ExpectPosition(GetPosition(), start, "position after loading the state");
			ExpectSame(RecordSteps(false), positions);
		}
		Done("states loaded in the middle of an instruction");

		//Saved while the sound processor is stopped: the console goes to the next instruction of the main one
		RunTo(Sound, SoundFunction);
		stringstream soundState;
		{
			//(The application also stops the game before saving)
			auto lock = _test.Emu.AcquireLock();
			_test.Emu.GetSaveStateManager()->SaveState(soundState);
		}
		WaitForBreak();
		start = GetPosition();
		positions = RecordSteps(false);
		Expect(LoadState(soundState), "state loaded");
		WaitForBreak();
		ExpectPosition(GetPosition(), start, "position after loading the state");
		ExpectSame(RecordSteps(false), positions);
		Done("states saved while the sound processor is stopped");
	}

	void CheckOneWindow()
	{
		//Without the debugger's windows, nothing stops the console: it still goes on from a state that was saved in the middle of a frame
		RunTo(Main, Get(CallSub));
		stringstream saved;
		_test.Emu.GetSaveStateManager()->SaveState(saved);
		uint32_t loops = ReadRam(Counter);
		for(int i = 0; i < 3; i++) {
			_test.OpenDebuggerWindows(false);
			_test.Emu.GetSettings()->SetDebuggerFlag(DebuggerFlags::DreamcastSh4DebuggerEnabled, i == 1);
			_test.Emu.GetSettings()->SetDebuggerFlag(DebuggerFlags::DreamcastArm7DebuggerEnabled, i == 2);
			Step(Main, 1, StepType::PpuFrame);
			Expect(LoadState(saved), "state loaded");
			Expect(ReadRam(Counter) == loops, "memory after loading the state");
			Step(Main, 3, StepType::PpuFrame);
			uint32_t count = ReadRam(Counter) - loops;
			Expect(count > 20000 && count < 60000 && ReadRam(Counter + 4) == 16 && ReadRam(Counter + 8) == 15, "loops in 3 frames: " + std::to_string(count));
		}

		//The window of the other processor is opened while the game is stopped: its next instruction is shown
		_test.OpenDebuggerWindows(false);
		for(uint32_t address = 0; address < 0x200; address += 4) {
			_debugger->GetDisassembler()->InvalidateCache({ (int32_t)address, MemoryType::DreamcastSoundRam }, Sound);
		}
		Step(Main, 1, StepType::PpuFrame);
		uint32_t pc = GetPc(Sound);
		vector<CodeLineData> lines(1);
		uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(Sound, pc, lines.data(), 1);
		Expect(pc < 0x200 && lineCount == 1 && lines[0].Address == (int32_t)pc && lines[0].OpSize == 4, "next instruction of the ARM7: " + HexUtilities::ToHex32(pc) + ", line " + HexUtilities::ToHex32(lines[0].Address));
		_test.OpenDebuggerWindows(true);
		Step(Main, 1, StepType::PpuFrame);
		RunTo(Sound, SoundCall);
		Done("windows opened and closed");
	}

	void CheckNoStepBack()
	{
		//The states are too big (27 MB) to save one for each instruction
		Expect(!_debugger->GetDebuggerFeatures(Main).StepBack && !_debugger->GetDebuggerFeatures(Sound).StepBack, "processors with step back");
		Done("no step back");
	}

	void CheckViews()
	{
		//Trace logger
		RunTo(Main, Get(StoreCounter));
		unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
		options->Enabled = true;
		strcpy(options->Format, "[PC,h] [Disassembly][EffectiveAddress] [MemoryValue,h] | R4 [R4,h]");
		_debugger->GetTraceLogger(Main)->SetOptions(*options);
		_debugger->ClearExecutionTrace();
		uint32_t value = GetState().R[4];
		RunTo(Main, Get(CallFunction));
		vector<TraceRow> rows(20);
		uint32_t rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 20);
		options->Enabled = false;
		_debugger->GetTraceLogger(Main)->SetOptions(*options);

		//The last rows are returned first. The values are those of the memory when the rows are read.
		string suffix = " | R4 " + HexUtilities::ToHex(value);
		string number = HexUtilities::ToHex32(value);
		auto getPc = [&](uint32_t address) { return HexUtilities::ToHex32(address | 0x80000000) + " "; };
		vector<string> expected = {
			getPc(Get(StoreCounter)) + "MOV.L R4,@R8 [$8C230000] = $" + number + suffix,
			getPc(Get(LoadCounter)) + "MOV.L @R8,R6 [$8C230000] = $" + number + suffix,
			getPc(Get(LoadCounter) + 2) + "MOV.L @($" + HexUtilities::ToHex32((Get(RecursiveFunction) & 0xFFFF00) | 0x8C000000).substr(0, 5),
		};
		Expect(rowCount == expected.size(), "number of rows in the trace: " + std::to_string(rowCount));
		for(size_t i = 0; i < std::min<size_t>(rowCount, expected.size()); i++) {
			string text = rows[rowCount - 1 - i].LogOutput;
			Expect(text.compare(0, expected[i].size(), expected[i]) == 0, "trace: " + text + ", expected " + expected[i]);
			Expect(rows[rowCount - 1 - i].ProgramCounter == Get(StoreCounter) + i * 2, "address in the trace: " + HexUtilities::ToHex32(rows[rowCount - 1 - i].ProgramCounter));
		}

		//All the instructions are logged, also those that the engine translates: the same number as in the program
		RunTo(Main, Get(Loop));
		options->Enabled = true;
		strcpy(options->Format, "[PC,h] [Disassembly] [FR4] [PR,h]");
		_debugger->GetTraceLogger(Main)->SetOptions(*options);
		_debugger->ClearExecutionTrace();
		RunTo(Main, Get(CallTrap));
		rows.resize(100);
		rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 100);
		options->Enabled = false;
		_debugger->GetTraceLogger(Main)->SetOptions(*options);
		Expect(rowCount == 24 || rowCount > 34, "number of rows for the first part of the loop: " + std::to_string(rowCount));

		RunTo(Sound, SoundLoop);
		options->Enabled = true;
		strcpy(options->Format, "[PC,h] [Disassembly][EffectiveAddress] [MemoryValue,h] R0 [R0,h] [CPSR] [Mode]");
		_debugger->GetTraceLogger(Sound)->SetOptions(*options);
		_debugger->ClearExecutionTrace();
		RunTo(Sound, SoundFunction);
		rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 20);
		options->Enabled = false;
		_debugger->GetTraceLogger(Sound)->SetOptions(*options);
		number = HexUtilities::ToHex32(_test.Read32(MemoryType::DreamcastSoundRam, 0x1000));
		vector<string> expectedSound = { "0140 LDR R3, [R2] [$001000] = $" + number, "0144 ADD R3, R3, #$01", "0148 STR R3, [R2] [$001000] = $" + number, "014C BL $00000180" };
		Expect(rowCount == expectedSound.size(), "number of rows in the trace of the ARM7: " + std::to_string(rowCount));
		for(size_t i = 0; i < std::min<size_t>(rowCount, expectedSound.size()); i++) {
			string text = rows[rowCount - 1 - i].LogOutput;
			Expect(text.compare(0, expectedSound[i].size(), expectedSound[i]) == 0 && text.find(" SVC") != string::npos, "trace: " + text + ", expected " + expectedSound[i]);
		}
		Done("trace logger");

		//Disassembly
		vector<CodeLineData> lines(12);
		auto getLines = [&](CpuType cpu, uint32_t addr) {
			vector<string> text;
			uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(cpu, addr, lines.data(), 12);
			for(uint32_t i = 0; i < lineCount; i++) {
				if(lines[i].Text[0]) {
					text.push_back(HexUtilities::ToHex32(lines[i].Address) + " " + (char*)lines[i].Text);
				}
			}
			return text;
		};
		auto expectLines = [&](const vector<string>& text, const vector<string>& expectedText) {
			for(size_t i = 0; i < expectedText.size(); i++) {
				string line = i < text.size() ? text[i] : "";
				Expect(line.compare(0, expectedText[i].size(), expectedText[i]) == 0, "disassembly: " + line + ", expected " + expectedText[i]);
			}
		};
		auto address = [](uint32_t value) { return HexUtilities::ToHex32(value) + " "; };
		expectLines(getLines(Main, Get(CallSub)), {
																	address(Get(CallSub)) + "BSR $" + HexUtilities::ToHex32(Get(SubFunction) | 0x80000000),
																	address(Get(CallSub) + 2) + "NOP",
																	address(Get(CallSub) + 4) + "LDS.L @R15+,PR",
																	address(Get(CallSub) + 6) + "RTS",
																});
		//(The size of the values depends on a register)
		expectLines(getLines(Main, Get(StoreFloat)), {
																		address(Get(StoreFloat)) + "FMOV.S FR4,@R3",
																		address(Get(StoreFloat) + 2) + "FLDI1 FR5",
																		address(Get(StoreFloat) + 4) + "FSCHG",
																		address(Get(StoreFloat) + 6) + "ADD #24,R3",
																		address(Get(StorePair)) + "FMOV.D DR4,@-R3",
																		address(Get(LoadPair)) + "FMOV.D @R3+,DR6",
																		address(Get(LoadPair) + 2) + "FSCHG",
																	});
		expectLines(getLines(Sound, SoundLoop), {
																 "00000140 LDR R3, [R2]",
																 "00000144 ADD R3, R3, #$01",
																 "00000148 STR R3, [R2]",
																 "0000014C BL $00000180",
																 "00000150 STR R0, [R2, #$04]",
																 "00000154 B $00000140",
															 });

		//The code ends after a return instruction (SH-4: after its delay slot), what comes next are the constants of the program
		auto expectEnd = [&](CpuType cpu, uint32_t lastInstruction, uint32_t end) {
			string name = "disassembly after the end of a function at " + HexUtilities::ToHex32(lastInstruction);
			uint8_t size = cpu == Main ? 2 : 4;
			uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(cpu, lastInstruction, lines.data(), 12);
			Expect(lineCount == 12 && lines[0].Address == (int32_t)lastInstruction && lines[0].OpSize == size, name + ": last instruction");
			Expect((lines[1].Flags & (LineFlags::BlockEnd | LineFlags::Empty)) == (LineFlags::BlockEnd | LineFlags::Empty), name + ": no empty line");
			for(uint32_t i = 1; i < lineCount && lines[i].Address < (int32_t)end; i++) {
				Expect(lines[i].OpSize == 0, name + ": " + HexUtilities::ToHex32(lines[i].Address) + " " + (char*)lines[i].Text);
			}
		};
		expectEnd(Main, Get(SubFunction) + 2, Get(StackFunction));
		expectEnd(Main, Get(HandleTrap) + 4, Get(HandleInterrupt));
		expectEnd(Sound, SoundFunction + 8, 0x1000);
		_debugger->GetDisassembler()->GetDisassemblyOutput(Main, Get(SubFunction), lines.data(), 2);
		Expect(lines[0].OpSize == 2 && lines[1].OpSize == 2, "disassembly of a delay slot");

		//Values of the memory beside the instructions
		_test.Emu.GetSettings()->GetDebugConfig().ShowMemoryValues = true;
		RunTo(Main, Get(StoreCounter));
		lines = {};
		lines.resize(12);
		_debugger->GetDisassembler()->GetDisassemblyOutput(Main, Get(StoreCounter), lines.data(), 12);
		for(uint32_t offset : { 0, 2 }) {
			auto line = std::find_if(lines.begin(), lines.end(), [&](CodeLineData& data) { return data.Address == (int32_t)(Get(StoreCounter) + offset) && data.OpSize == 2; });
			Expect(line != lines.end(), "disassembly with values: line not found");
			if(line != lines.end()) {
				Expect(
					(line->EffectiveAddress.Address & 0x1FFFFFFF) == Base + Counter && line->EffectiveAddress.ValueSize == 4 && line->Value == ReadRam(Counter),
					"disassembly with values: [" + HexUtilities::ToHex32((uint32_t)line->EffectiveAddress.Address) + "] = " + HexUtilities::ToHex32(line->Value));
			}
		}
		_test.Emu.GetSettings()->GetDebugConfig().ShowMemoryValues = false;

		//Code that is replaced without the processor (like by a save state) isn't shown any more
		uint32_t offset = Get(SubFunction) + 2 - Base;
		_test.WriteRaw(MemoryType::DreamcastWorkRam, offset, 0x33);
		expectLines(getLines(Main, Get(SubFunction) + 2), { address(Get(SubFunction) + 2) + "unidentified" });
		RunTo(Main, Get(SubFunction) + 2);
		expectLines(getLines(Main, Get(SubFunction) + 2), { address(Get(SubFunction) + 2) + "ADD #51,R0" });
		_test.WriteRaw(MemoryType::DreamcastWorkRam, offset, 0x01);
		RunTo(Main, Get(SubFunction) + 2);
		expectLines(getLines(Main, Get(SubFunction) + 2), { address(Get(SubFunction) + 2) + "ADD #1,R0" });
		Done("disassembly");
	}

	void CheckTranslatedCode()
	{
		//Code that runs without calling the debugger for each instruction is shown, too
		uint32_t start = Get(CallTrap) + 2;
		uint32_t end = Get(CallRecursive);
		for(uint32_t addr = Get(Loop); addr < Get(AfterCallSelf); addr += 2) {
			_debugger->GetDisassembler()->InvalidateCache({ (int32_t)(addr - Base), MemoryType::DreamcastWorkRam }, Main);
		}
		_test.OpenDebuggerWindows(false);
		Step(Main, 1, StepType::PpuFrame);
		_test.OpenDebuggerWindows(true);
		Step(Main, 2, StepType::PpuFrame);
		vector<CodeLineData> lines(30);
		uint32_t count = _debugger->GetDisassembler()->GetDisassemblyOutput(Main, start, lines.data(), 30);
		std::set<int32_t> found;
		for(uint32_t i = 0; i < count; i++) {
			if(lines[i].OpSize == 2 && (lines[i].Flags & LineFlags::VerifiedCode)) {
				found.insert(lines[i].Address);
			}
		}
		for(uint32_t addr = start; addr < end; addr += 2) {
			Expect(found.count((int32_t)addr) == 1, "instruction not shown: " + HexUtilities::ToHex32(addr));
		}

		//The instructions at the breakpoints are the only ones that are slower: the game has nearly its normal speed
		SetBreakpoints({ CreateBreakpoint(Main, BreakpointTypeFlags::Execute, MemoryType::DreamcastSh4Memory, 0x0C000100, 0x0C000100) });
		uint32_t loops = ReadRam(Counter);
		auto time = std::chrono::steady_clock::now();
		Step(Main, 60, StepType::PpuFrame);
		double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - time).count();
		loops = ReadRam(Counter) - loops;
		SetBreakpoints({});
		std::cout << "     60 frames with the debugger's windows: " << seconds << " s\n";
		Expect(loops > 60 * 8000, "loops in 60 frames: " + std::to_string(loops));
		Done("code that the debugger doesn't see");
	}

	void CheckMemoryMap()
	{
		//The debugger's window shows what comes next in the memory map until it is full: every memory can be in it, and the parts without any
		constexpr uint32_t lineCount = 60;
		vector<CodeLineData> lines(lineCount);
		Disassembler* disassembler = _debugger->GetDisassembler();
		DebugConfig& cfg = _test.Emu.GetSettings()->GetDebugConfig();
		cfg.ShowMemoryValues = true;

		for(CpuType cpu : { Main, Sound }) {
			MemoryType map = DebugUtilities::GetCpuMemoryType(cpu);
			uint32_t mapSize = _debugger->GetMemoryDumper()->GetMemorySize(map);

			std::set<uint32_t> addresses = { 0, 2, mapSize / 2, mapSize - 0x20000, mapSize - 2, GetPc(cpu) };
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
			Expect(addresses.size() > (cpu == Sound ? 8 : 25), "number of places in the memory map: " + std::to_string(addresses.size()));

			for(int option = 0; option < 4; option++) {
				cfg.ShowUnidentifiedData = option == 1;
				cfg.DisassembleUnidentifiedData = option >= 2;
				cfg.ShowJumpLabels = option == 3;
				for(uint32_t addr : addresses) {
					string name = DebugUtilities::AddressToHex(cpu, addr) + ", options " + std::to_string(option);
					uint32_t count = disassembler->GetDisassemblyOutput(cpu, addr, lines.data(), lineCount);
					Expect(count > 0 && (count == lineCount || lines[count - 1].Address >= (int32_t)(mapSize - 0x10000)), "lines at " + name + ": " + std::to_string(count));
					for(uint32_t i = 1; i < count; i++) {
						Expect(lines[i].Address >= lines[i - 1].Address, "order of the lines at " + name);
						if(option >= 2 && lines[i].OpSize > 0 && lines[i - 1].OpSize > 0) {
							//(the code is read by blocks of 64 KB: an instruction can be cut by the end of a block)
							Expect(
								lines[i].Address == lines[i - 1].Address + lines[i - 1].OpSize || (lines[i].Address & 0xFFFF) == 0,
								"line after an instruction at " + name + ": " + HexUtilities::ToHex32(lines[i - 1].Address) + " " + (char*)lines[i - 1].Text + ", then " + HexUtilities::ToHex32(lines[i].Address));
						}
					}

					int32_t next = disassembler->GetDisassemblyRowAddress(cpu, addr, 20);
					int32_t previous = disassembler->GetDisassemblyRowAddress(cpu, addr, -20);
					Expect(next >= (int32_t)addr && next < (int32_t)mapSize && (next > (int32_t)addr || addr >= mapSize - 0x10000), "20 lines after " + name + ": " + HexUtilities::ToHex32(next));
					Expect(previous <= (int32_t)addr && previous >= 0 && (previous < (int32_t)addr || addr == 0), "20 lines before " + name + ": " + HexUtilities::ToHex32(previous));
				}
			}
			cfg.ShowUnidentifiedData = false;
			cfg.DisassembleUnidentifiedData = false;
			cfg.ShowJumpLabels = false;
		}
		cfg.ShowMemoryValues = false;
		Done("disassembly of the complete memory map");

		//Search in the code
		DisassemblySearch* search = _debugger->GetDisassemblySearch();
		DisassemblySearchOptions options = {};
		string trapText = "trapa";
		int32_t trap = search->SearchDisassembly(Main, trapText.c_str(), 0x00100000, options);
		Expect(trap == (int32_t)Get(CallTrap), "search: " + HexUtilities::ToHex32(trap) + ", expected " + HexUtilities::ToHex32(Get(CallTrap)));
		options.SearchBackwards = true;
		trap = search->SearchDisassembly(Main, trapText.c_str(), 0x0FFFFFFE, options);
		Expect(trap == (int32_t)Get(CallTrap), "search backwards: " + HexUtilities::ToHex32(trap));
		options.SearchBackwards = false;

		//The work RAM is 4 times in the memory map: each line is only found once
		vector<CodeLineData> results(500);
		uint32_t resultCount = search->FindOccurrences(Main, trapText.c_str(), options, results.data(), (uint32_t)results.size());
		std::set<int32_t> found;
		for(uint32_t i = 0; i < resultCount; i++) {
			found.insert(results[i].Address);
			Expect(results[i].Address < 0x0D000000, "occurrence in a copy of the RAM: " + HexUtilities::ToHex32(results[i].Address));
		}
		Expect(found.size() == resultCount && found.count((int32_t)Get(CallTrap)) == 1, "find occurrences: " + std::to_string(resultCount));

		for(CpuType cpu : { Main, Sound }) {
			auto start = std::chrono::steady_clock::now();
			int32_t result = search->SearchDisassembly(cpu, "this text is nowhere", cpu == Main ? 0x0F000000 : 0x1000, options);
			double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
			std::cout << "     search of the complete memory map: " << seconds << " s\n";
			Expect(result == -1, "search of a text that is nowhere: " + HexUtilities::ToHex32(result));
		}
		Done("search in the disassembly");
	}

	void CheckScripts()
	{
		//The script's window doesn't open the debugger's ones: the processors' instructions are only given to the script
		_test.OpenDebuggerWindows(false);
		string script = R"lua(
			local loops, sound, writes, reads = 0, 0, 0, 0
			-- (The same addresses as the program: $8C...)
			local label = function(i) return emu.read32(0x8C200000 + (32 + i) * 4, emu.memType.dreamcastSh4Memory) end
			local call = label(3) | 0x80000000
			local addressErrors = 0
			emu.addMemoryCallback(function() loops = loops + 1 end, emu.callbackType.exec, call, call, emu.cpuType.dreamcastSh4, emu.memType.dreamcastSh4Memory)
			emu.addMemoryCallback(function() sound = sound + 1 end, emu.callbackType.exec, 0x180, 0x180, emu.cpuType.dreamcastArm7, emu.memType.dreamcastArm7Memory)
			emu.addMemoryCallback(function(address, value) writes = writes + 1 end, emu.callbackType.write, 0x230000, 0x230000, emu.cpuType.dreamcastSh4, emu.memType.dreamcastWorkRam)
			emu.addMemoryCallback(function(address, value)
				reads = reads + 1
				if address ~= 0x8C230000 or emu.read32(address, emu.memType.dreamcastSh4Memory) ~= value then addressErrors = addressErrors + 1 end
			end, emu.callbackType.read, 0x8C230000, 0x8C230000, emu.cpuType.dreamcastSh4, emu.memType.dreamcastSh4Memory)

			local frames, start, startSound = 0, 0, 0
			local read = function(offset) return emu.read32(offset, emu.memType.dreamcastWorkRam) end
			local readSound = function() return emu.read32(0x1000, emu.memType.dreamcastSoundRam) end
			emu.addEventCallback(function()
				frames = frames + 1
				if frames == 2 then
					loops, sound, writes, reads = 0, 0, 0, 0
					start, startSound = read(0x230000), readSound()
				elseif frames == 5 then
					local state = emu.getState()
					local near = function(a, b) return math.abs(a - b) <= 1 end
					local count = read(0x230000) - start
					local ok = count > 100 and near(loops, count) and near(sound, readSound() - startSound) and near(writes, count) and math.abs(reads - count * 2) <= 2
					ok = ok and math.abs(state["cpu.fr4"] - count - start) <= 1 and state["cpu.fr5"] == 1.0 and addressErrors == 0
					ok = ok and emu.convertAddress(0x230000, emu.memType.dreamcastWorkRam, emu.cpuType.dreamcastSh4).address == 0x8C230000
					emu.log(string.format("RESULT %s %08X", tostring(ok), state["cpu.r8"]) .. string.format(" (%d %d %d %d %d, %f)", count, loops, sound, writes, reads, state["cpu.fr4"]))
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
		Expect(log.find("RESULT true 8C230000") != string::npos, "script: " + log);
		_test.OpenDebuggerWindows(true);
		Done("Lua script");
	}

	//Labels of mmu.elf (tests/Dreamcast/src/mmu.s)
	enum VirtualLabel
	{
		CodeLoop,
		CodeWrite,
		CodeDelayLoop,
		CodePageEnd, //The delay slot of the jump at the end of the page before it
		CodeNextPage,
		CodeCall,
		AfterCodeCall,
		CodeFunction
	};

	uint32_t GetVirtual(VirtualLabel label) { return _test.GetResult(32 + label); }
	uint32_t GetReal(VirtualLabel label) { return _test.GetResult(48 + label); }

	void CheckVirtualCode()
	{
		//The debugger shows and uses the real addresses, the registers contain the virtual ones
		for(VirtualLabel label : { CodeLoop, CodeWrite, CodePageEnd, CodeNextPage, CodeFunction }) {
			RunTo(Main, GetReal(label));
			Expect(GetState().PC == GetVirtual(label), "virtual address: " + HexUtilities::ToHex32(GetState().PC) + ", expected " + HexUtilities::ToHex32(GetVirtual(label)));
		}

		//The jump is the last instruction of its page, what comes next in the program is in another part of the memory
		uint32_t jump = 0x0C315FFE;
		RunTo(Main, jump);
		Expect(GetState().PC == GetVirtual(CodePageEnd) - 2, "virtual address of the jump");
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, GetReal(CodePageEnd), "delay slot in another page");
		Step(Main, 1, StepType::Step);
		ExpectPc(Main, GetReal(CodeNextPage), "after the jump");

		//When the page of the function isn't in the processor's table, the program first adds it: try again with the next call
		uint32_t missHandler = (GetState().VBR & 0x1FFFFFFF) + 0x400;
		for(int i = 0; i < 4; i++) {
			//(This function has two copies: at 00113100, and in the pages that the engine finds in the tables of Windows CE)
			size_t count = 0;
			uint32_t target = missHandler;
			for(int j = 0; j < 20 && target == missHandler; j++) {
				RunTo(Main, GetReal(CodeCall));
				count = GetCallstack(Main).size();
				Step(Main, 2, StepType::Step);
				target = GetPc(Main);
			}
			Expect(target == GetReal(CodeFunction) || target == 0x0C2FB100, "step into the function: " + HexUtilities::ToHex32(target));
			vector<StackFrameInfo> frames = GetCallstack(Main);
			Expect(frames.size() == count + 1 && IsFrame(frames.back(), GetReal(CodeCall), target, GetReal(AfterCodeCall)), "call stack");
			Step(Main, 1, StepType::StepOut);
			ExpectPc(Main, GetReal(AfterCodeCall), "step out of the function");
			RunTo(Main, GetReal(CodeCall));
			Step(Main, 1, StepType::StepOver);
			ExpectPc(Main, GetReal(AfterCodeCall), "step over the function");
		}
		Done("virtual memory: code");

		//The memory that an instruction uses, in the disassembly, in the watch window and in the trace logger
		_test.Emu.GetSettings()->GetDebugConfig().ShowMemoryValues = true;
		for(int i = 0; i < 30; i++) {
			RunTo(Main, GetReal(CodeWrite));
			uint32_t virtualAddress = GetState().R[8] + 8;
			uint32_t address = 0x0C300000 | ((virtualAddress & 0x7F000) ^ 0x5000) | (virtualAddress & 0xFFF);
			vector<CodeLineData> lines(4);
			_debugger->GetDisassembler()->GetDisassemblyOutput(Main, GetReal(CodeWrite), lines.data(), 4);
			//(The first time, the page isn't in the processor's table)
			bool isKnown = _test.Console->GetRealAddress(virtualAddress) >= 0;
			Expect(isKnown || i < 24, "page of " + HexUtilities::ToHex32(virtualAddress));
			if(isKnown) {
				Expect(_test.Console->GetRealAddress(virtualAddress) == address, "real address of " + HexUtilities::ToHex32(virtualAddress));
				Expect(lines[0].EffectiveAddress.Address == address && lines[0].Value == ReadRam(address - Base), "disassembly with values: " + HexUtilities::ToHex32((uint32_t)lines[0].EffectiveAddress.Address) + ", expected " + HexUtilities::ToHex32(address));
				EvalResultType type;
				Expect(_debugger->EvaluateExpression("{r8 + 8}", Main, type, false) == (ReadRam(address - Base) & 0xFFFF), "{register}");
				Expect(_debugger->EvaluateExpression("{$" + HexUtilities::ToHex32(virtualAddress) + "}", Main, type, false) == (ReadRam(address - Base) & 0xFFFF), "{virtual address}");
				Expect(_debugger->EvaluateExpression("{$" + HexUtilities::ToHex32(address | 0x80000000) + "}", Main, type, false) == (ReadRam(address - Base) & 0xFFFF), "{real address}");
			} else {
				Expect(lines[0].EffectiveAddress.Address < 0, "address of a page that isn't known");
			}
		}
		_test.Emu.GetSettings()->GetDebugConfig().ShowMemoryValues = false;
		Done("virtual memory: addresses in the registers");
	}

	void CheckVirtualAccesses()
	{
		struct Case
		{
			const char* Name;
			BreakpointTypeFlags Type;
			uint32_t Address;
			uint32_t Pc; //0: in the main program, which isn't in the virtual memory
		};
		vector<Case> cases = {
			{ "first page", BreakpointTypeFlags::Read, 0x0C325000, GetReal(CodeLoop) },
			{ "write in the first page", BreakpointTypeFlags::Write, 0x0C325008, GetReal(CodeWrite) },
			{ "write in a delay slot", BreakpointTypeFlags::Write, 0x0C34102C, GetReal(CodeDelayLoop) + 4 },
			{ "tables of Windows CE", BreakpointTypeFlags::Write, 0x0C2F3000, 0 },
		};
		for(Case& test : cases) {
			SetBreakpoints({ CreateBreakpoint(Main, test.Type, MemoryType::DreamcastSh4Memory, test.Address, test.Address) });
			if(test.Pc) {
				//(The main program also reads these values, with their real addresses)
				RunUntil(test.Pc);
			} else {
				_debugger->Run();
				WaitForBreak();
				Expect((GetPc(Main) & 0xFFFFE000) == 0x0C020000, string(test.Name) + ": at " + HexUtilities::ToHex32(GetPc(Main)));
			}
			SetBreakpoints({});
			MemoryOperationInfo operation = _debugger->GetInstructionProgress(Main).LastMemOperation;
			Expect(operation.Address == test.Address, string(test.Name) + ": address " + HexUtilities::ToHex32(operation.Address));
			if(test.Type == BreakpointTypeFlags::Write) {
				//The value is written by the next step
				Step(Main, 1, StepType::Step);
				Expect(ReadRam(test.Address - Base) == (uint32_t)operation.Value, string(test.Name) + ": value " + HexUtilities::ToHex32(operation.Value));
			}
		}

		//Before the program adds a page to the processor's table, the debugger can't know where an access goes. It must not guess.
		for(int i = 0; i < 2; i++) {
			SetBreakpoints({
				CreateBreakpoint(Main, (BreakpointTypeFlags)((int)BreakpointTypeFlags::Read | (int)BreakpointTypeFlags::Write), MemoryType::DreamcastSh4Memory, 0x00100000, 0x0017FFFF),
				CreateBreakpoint(Main, (BreakpointTypeFlags)((int)BreakpointTypeFlags::Read | (int)BreakpointTypeFlags::Write), MemoryType::DreamcastSh4Memory, 0x02000000, 0x0200FFFF),
			});
			unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
			options->Enabled = i == 1;
			strcpy(options->Format, "[PC,h]");
			_debugger->GetTraceLogger(Main)->SetOptions(*options);
			uint32_t frame = _test.Emu.GetFrameCount();
			uint32_t misses = _test.GetResult(2);
			Step(Main, 5, StepType::PpuFrame);
			Expect(_test.Emu.GetFrameCount() == frame + 5, "stopped at a wrong address: " + HexUtilities::ToHex32(GetPc(Main)) + ", " + HexUtilities::ToHex32(_debugger->GetInstructionProgress(Main).LastMemOperation.Address));
			Expect(_test.GetResult(2) > misses + 100, "pages added in 5 frames: " + std::to_string(_test.GetResult(2) - misses));
			options->Enabled = false;
			_debugger->GetTraceLogger(Main)->SetOptions(*options);
			SetBreakpoints({});
		}
		Done("virtual memory: breakpoints on memory accesses");
	}

	void CheckVirtualStates()
	{
		for(VirtualLabel label : { CodeLoop, CodePageEnd, CodeFunction }) {
			RunTo(Main, GetReal(label));
			stringstream saved;
			_test.Emu.GetSaveStateManager()->SaveState(saved);
			vector<Position> positions;
			uint32_t memory = 0;
			for(int i = 0; i < 3; i++) {
				if(i > 0) {
					RunTo(Main, GetReal(CodeWrite));
				}
				Expect(LoadState(saved), "state loaded");
				WaitForBreak();
				vector<Position> steps = RecordSteps(false);
				if(i == 0) {
					positions = steps;
					memory = GetRamChecksum(_test);
				} else {
					ExpectSame(steps, positions);
					Expect(GetRamChecksum(_test) == memory, "memory after 3 frames");
				}
			}
		}
		Done("virtual memory: states saved in the middle of a frame");

		//The program checks its own results
		Step(Main, 10, StepType::PpuFrame);
		Expect(_test.GetResult(0) > 100 && _test.GetResult(3) == 0 && _test.GetResult(5) == 0, "results: " + std::to_string(_test.GetResult(0)) + " loops, " + std::to_string(_test.GetResult(3)) + " exceptions, " + std::to_string(_test.GetResult(5)) + " errors");
		Done("virtual memory: results of the program");
	}

public:
	DebuggerChecker(std::function<void(string, bool)> check) : _check(check) {}

	//Virtual addresses, like in the games made with Windows CE
	void RunVirtualMemory(fs::path folder)
	{
		_test.Emu._isRunAheadFrame = false;
		if(!_test.Load(folder / "mmu.elf", true)) {
			_check("mmu.elf", false);
			return;
		}
		_debugger = _test.InitDebugger();
		_test.OpenDebuggerWindows(true);
		WaitFor([&]() { return _test.GetResult(0) > 0; });
		CheckVirtualCode();
		CheckVirtualAccesses();
		CheckVirtualStates();
		_debugger->Run();
		_test.Emu.StopDebugger();
		_test.Emu.Stop(false);
	}

	//Virtual addresses, like in the programs made with KallistiOS (tests/Dreamcast/src/main.c, run_tests): the processor's table also has the
	//target of the store queues
	void RunProcessorTable(fs::path folder)
	{
		_test.Emu._isRunAheadFrame = false;
		if(!_test.Load(folder / "tlb.elf", true)) {
			_check("tlb.elf", false);
			return;
		}
		_debugger = _test.InitDebugger();
		_test.OpenDebuggerWindows(true);
		WaitFor([&]() { return _test.GetResult(0) > 10; });

		struct Case
		{
			const char* Name;
			uint32_t Offset; //In the work RAM
			uint16_t OpCode;
			uint16_t OpCodeMask;
		};
		for(const Case& test : { Case { "page of 1 MB", 0x404000, 0x2002, 0xF00F }, Case { "page of 4 KB that was missing", 0x605000, 0x2002, 0xF00F }, Case { "store queue", 0x540000, 0x0083, 0xF0FF }, Case { "store queue, other page", 0x650000, 0x0083, 0xF0FF } }) {
			RunTo(CreateBreakpoint(Main, BreakpointTypeFlags::Write, MemoryType::DreamcastWorkRam, test.Offset + 2, test.Offset + 2));
			MemoryOperationInfo operation = _debugger->GetInstructionProgress(Main).LastMemOperation;
			Expect(operation.Type == MemoryOperationType::Write && operation.Address == Base + test.Offset, string(test.Name) + ": address " + HexUtilities::ToHex32(operation.Address));
			uint32_t pc = GetPc(Main);
			uint16_t opCode = (uint16_t)(ReadRam((pc - Base) & ~3) >> ((pc & 2) * 8));
			Expect((opCode & test.OpCodeMask) == test.OpCode, string(test.Name) + ": instruction " + HexUtilities::ToHex(opCode) + " at " + HexUtilities::ToHex32(pc));
			Expect(MemoryWindowCheck::Run(_test.Emu), string(test.Name) + ": memory viewer at the breakpoint");
			uint32_t value = (uint32_t)operation.Value;
			Step(Main, 1, StepType::Step);
			Expect(ReadRam(test.Offset) == value, string(test.Name) + ": value " + std::to_string(ReadRam(test.Offset)) + ", expected " + std::to_string(value));
		}
		Done("processor's table: accesses");

		//The program checks its own results
		Step(Main, 5, StepType::PpuFrame);
		uint32_t count = _test.GetResult(1);
		Expect(count > 10 && _test.GetResult(2) == (1u << count) - 1, "results: " + HexUtilities::ToHex32(_test.GetResult(2)));
		Done("processor's table: results of the program");
		_debugger->Run();
		_test.Emu.StopDebugger();
		_test.Emu.Stop(false);
	}

	void Run(fs::path folder)
	{
		_test.Emu._isRunAheadFrame = false;
		if(!_test.Load(folder / "debug.elf", true)) {
			_check("debug.elf", false);
			return;
		}
		_debugger = _test.InitDebugger();
		_test.OpenDebuggerWindows(true);
		WaitFor([&]() { return ReadRam(Counter) > 1000 && _test.Read32(MemoryType::DreamcastSoundRam, 0x1000) > 1000; });

		CheckSteps();
		CheckInterruptedCalls();
		CheckMemoryBreakpoints();
		CheckTimeSteps();
		CheckChanges();
		CheckCodeChanges();
		CheckStates();
		CheckOneWindow();
		CheckNoStepBack();
		CheckViews();
		CheckTranslatedCode();
		CheckMemoryMap();
		CheckScripts();

		_debugger->Run();
		_test.Emu.StopDebugger();
		uint32_t frame = _test.Emu.GetFrameCount();
		Expect(WaitFor([&]() { return _test.Emu.GetFrameCount() > frame + 5; }), "the game doesn't go on");
		_test.Emu.Stop(false);
		Done("closed");
	}
};

//The debugger shows the address that each instruction is going to use: this class runs programs without MesenSP's debugger, and compares
//these addresses with the accesses and the jumps that come after it
class EffectiveAddressChecker final : public IDreamcastCoreHost
{
private:
	unique_ptr<DreamcastCore> _core;
	EffectiveAddressInfo _expected; //of the last instruction
	uint32_t _pc = 0;
	uint16_t _opCode = 0;
	uint32_t _accesses = 0;
	bool _isStarted = false;

	int64_t _jumpTarget = -1;
	uint16_t _jumpOpCode = 0;
	int _jumpDelay = 0;

	std::map<uint32_t, uint32_t> _checked; //by type of instruction
	int _errors = 0;

	void Error(string message)
	{
		if(++_errors <= 10) {
			std::cout << "  " << HexUtilities::ToHex32(_pc) << " " << Sh4DisUtils::Disassemble(_pc, _opCode, 0) << ": " << message << ", shown: " << HexUtilities::ToHex32((uint32_t)_expected.Address) << ", " << (int)_expected.ValueSize << " bytes\n";
		}
	}

	//These instructions read 2 values (MAC), only use the cache (the store queues are written by PREF, to another address), or don't exist
	//(the engine's own BIOS)
	static bool IsAddressHidden(uint16_t opCode)
	{
		return (opCode & 0xF00F) == 0x000F || (opCode & 0xF00F) == 0x400F || IsCacheInstruction(opCode) || opCode == 0x085B;
	}

	static bool IsCacheInstruction(uint16_t opCode)
	{
		uint16_t type = opCode & 0xF0FF;
		return type == 0x0083 || type == 0x0093 || type == 0x00A3 || type == 0x00B3;
	}

	static uint32_t GetInstructionType(uint16_t opCode, bool isPair)
	{
		switch(opCode >> 12) {
			case 0x0: return opCode & ((opCode & 0x0C) ? 0xF00F : 0xF0FF);
			case 0x4: return opCode & ((opCode & 0x80) && (opCode & 0x0F) != 0x02 && (opCode & 0x0F) != 0x06 ? 0xF08F : 0xF0FF);
			case 0x2:
			case 0x6: return opCode & 0xF00F;
			case 0x8:
			case 0xC: return opCode & 0xFF00;
			case 0xF: return (opCode & 0xF00F) | (isPair ? 0x10000 : 0);
			default: return opCode & 0xF000;
		}
	}

	//Like the addresses that the engine gives
	uint32_t GetDebugAddress(uint32_t addr)
	{
		int64_t realAddress = _core->GetRealAddress(addr);
		if(realAddress < 0 || realAddress >= 0xE0000000) {
			return (uint32_t)realAddress;
		}
		int64_t result = DreamcastCore::GetRelativeAddress(DreamcastCore::GetAbsoluteAddress((uint32_t)realAddress));
		return (uint32_t)(result >= 0 ? result : realAddress);
	}

	bool IsPair() { return (_core->GetFpscr() & 0x100000) != 0; }

	void ProcessAccess(DreamcastCpuId cpu, uint32_t addr, uint8_t size)
	{
		if(cpu == DreamcastCpuId::Sound || !_isStarted || _accesses++ > 0 || IsAddressHidden(_opCode)) {
			return;
		}
		if(_expected.ValueSize == 0 || GetDebugAddress((uint32_t)_expected.Address) != addr || _expected.ValueSize != size) {
			Error("uses address " + HexUtilities::ToHex32(addr) + ", " + std::to_string(size) + " bytes");
		} else {
			_checked[GetInstructionType(_opCode, IsPair())]++;
		}
	}

public:
	void ProcessLogMessage(bool isError, const char* message) override {}
	void ProcessVibration(int port, float power, uint32_t milliseconds) override {}
	void ProcessJump(uint32_t source, uint16_t opCode, uint32_t destination) override {}
	bool HasBreakRequest() override { return false; }
	void ProcessNewCode(uint32_t addr, uint32_t size, uint32_t fpscr) override {}
	void ProcessRead(DreamcastCpuId cpu, uint32_t addr, uint32_t& value, uint8_t size) override { ProcessAccess(cpu, addr, size); }
	void ProcessWrite(DreamcastCpuId cpu, uint32_t addr, uint32_t& value, uint8_t size) override { ProcessAccess(cpu, addr, size); }

	void ProcessInterrupt(DreamcastCpuId cpu, uint32_t returnAddress, uint32_t address) override
	{
		if(cpu == DreamcastCpuId::Main) {
			//(An exception can take the place of an access: mmu.elf)
			_jumpDelay = 0;
			_expected = {};
		}
	}

	void ProcessInstruction(DreamcastCpuId cpu, uint32_t pc, uint32_t opCode) override
	{
		if(cpu == DreamcastCpuId::Sound) {
			return;
		}

		if(_isStarted && _expected.ValueSize > 0 && _accesses == 0 && !IsAddressHidden(_opCode)) {
			Error("no memory access");
		}
		if(_jumpDelay > 0 && --_jumpDelay == 0) {
			if(GetDebugAddress((uint32_t)_jumpTarget) != pc) {
				Error("jumps to " + HexUtilities::ToHex32((uint32_t)_jumpTarget) + ", now at " + HexUtilities::ToHex32(pc));
			} else {
				_checked[GetInstructionType(_jumpOpCode, false)]++;
			}
		}

		_isStarted = true;
		_pc = pc;
		_opCode = (uint16_t)opCode;
		_accesses = 0;

		DreamcastSh4Registers registers = _core->GetSh4Registers();
		DreamcastSh4State state = {};
		memcpy(state.R, registers.R, sizeof(state.R));
		state.GBR = registers.GBR;
		state.PC = registers.PC;
		_expected = Sh4DisUtils::GetEffectiveAddress(_opCode, Sh4DisUtils::GetFlags(registers.FPSCR), state);
		if(_expected.Address >= 0 && _expected.ValueSize == 0) {
			//JMP, JSR, BRAF, BSRF: after the delay slot
			_jumpTarget = _expected.Address;
			_jumpOpCode = _opCode;
			_jumpDelay = 2;
		} else if(IsCacheInstruction(_opCode) && _expected.Address == state.R[(_opCode >> 8) & 0x0F]) {
			_checked[_opCode & 0xF0FF]++;
		}
	}

	bool HasError() { return _errors > 0; }

	//All the instructions that use an address
	string GetMissingInstructions()
	{
		static constexpr uint32_t types[] = {
			0x0004, 0x0005, 0x0006, 0x000C, 0x000D, 0x000E, 0x0003, 0x0023, 0x0083, 0x0093, 0x00A3, 0x00B3, 0x00C3, 0x1000, 0x2000, 0x2001, 0x2002, 0x2004, 0x2005, 0x2006, 0x4002, 0x4012, 0x4022, 0x4032, 0x4052, 0x4062, 0x40F2, 0x4003, 0x4013, 0x4023, 0x4033, 0x4043, 0x4083, 0x4006, 0x4016, 0x4026, 0x4036, 0x4056, 0x4066, 0x40F6, 0x4007, 0x4017, 0x4027, 0x4037, 0x4047, 0x4087, 0x400B, 0x402B, 0x401B, 0x5000, 0x6000, 0x6001, 0x6002, 0x6004, 0x6005, 0x6006, 0x8000, 0x8100, 0x8400, 0x8500, 0x9000, 0xD000, 0xC000, 0xC100, 0xC200, 0xC400, 0xC500, 0xC600, 0xCC00, 0xCD00, 0xCE00, 0xCF00, 0xF006, 0xF007, 0xF008, 0xF009, 0xF00A, 0xF00B, 0x1F006, 0x1F007, 0x1F008, 0x1F009, 0x1F00A, 0x1F00B
		};
		string missing;
		for(uint32_t type : types) {
			if(_checked.find(type) == _checked.end()) {
				missing += "  " + Sh4DisUtils::Disassemble(0, (uint16_t)type, type > 0xFFFF ? Sh4DisUtils::PairTransfer : 0) + "\n";
			}
		}
		return missing;
	}

	bool Run(fs::path program, uint32_t frameCount)
	{
		DreamcastSettings settings;
		settings.DiscPath = program.string();
		_core = DreamcastCore::Create(this, settings);
		if(!_core) {
			return false;
		}
		_isStarted = false;
		_jumpDelay = 0;
		_expected = {};

		DreamcastHooks hooks;
		hooks.Main = DreamcastHookMode::All;
		_core->SetHooks(hooks);
		DreamcastInput input;
		DreamcastFrame frame;
		bool ok = true;
		for(uint32_t i = 0; i < frameCount; i++) {
			ok &= _core->RunFrame(input, frame);
		}
		_core.reset();
		return ok;
	}
};
