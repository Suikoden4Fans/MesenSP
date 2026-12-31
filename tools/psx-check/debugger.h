//Uses the debugger like the application's windows do, while debug.exe (tests/PSX/src/debug.s) runs in its own thread

#pragma once
#include "Debugger/Breakpoint.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/Disassembler.h"
#include "Debugger/DisassemblySearch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/ITraceLogger.h"
#include "Debugger/LabelManager.h"
#include "Debugger/Profiler.h"
#include "Debugger/ScriptManager.h"
#include "PSX/Debugger/PsxDisUtils.h"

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
		NotTakenCall,
		AfterNotTakenCall,
		CallPointer,
		AfterCallPointer,
		StoreByte,
		StoreHalf,
		StoreLeft,
		StoreRight,
		LoadLeft,
		LoadRight,
		StoreGte,
		StoreScratchpad,
		StartDma,
		StartList,
		Function,
		CallSub,
		AfterCallSub,
		SubFunction,
		StackFunction,
		RecursiveFunction,
		CallSelf,
		AfterCallSelf,
		PointerFunction,
		HandleException,
		HandleTrap,
		HandleInterrupt,
		HandleVblank,
		HandleTimer,
		EndHandler
	};

	static constexpr CpuType Main = CpuType::Psx;
	static constexpr MemoryType Map = MemoryType::PsxMemory;

	//Data of the program in the work RAM
	static constexpr uint32_t Counter = 0x110000;
	static constexpr uint32_t TimerPeriod = 0x110018;
	static constexpr uint32_t DmaTarget = 0x112000;
	static constexpr uint32_t DmaSource = 0x113000;

	static constexpr uint32_t Vector = 0x80; //The processor continues here after an exception
	static constexpr uint32_t Hardware = DebugUtilities::PsxHardwarePosition;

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

	uint32_t ReadRam(uint32_t offset) { return _test.Read32(MemoryType::PsxWorkRam, offset); }
	void WriteRam(uint32_t offset, uint32_t value)
	{
		for(int i = 0; i < 4; i++) {
			_debugger->GetMemoryDumper()->SetMemoryValue(MemoryType::PsxWorkRam, offset + i, (uint8_t)(value >> (i * 8)));
		}
	}

	uint32_t Get(Label label) { return _test.GetResult(32 + label) & 0x1FFFFF; }

	uint32_t GetPc() { return _debugger->GetProgramCounter(Main, true); }
	PsxCpuState GetState() { return _test.Console->GetCpuState(true); }
	uint32_t GetRegister(string name)
	{
		for(int i = 0; i < 32; i++) {
			if(name == PsxDisUtils::GetRegisterName(i)) {
				return GetState().R[i];
			}
		}
		return 0;
	}

	void Expect(bool condition, string message)
	{
		if(!condition) {
			std::cout << "  " << message << "\n";
			_ok = false;
		}
	}

	void ExpectPc(uint32_t pc, string message)
	{
		uint32_t actual = GetPc();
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

	void Step(int32_t count, StepType type, BreakSource source = BreakSource::Unspecified)
	{
		_debugger->Step(Main, count, type, source);
		WaitForBreak();
	}

	static Breakpoint CreateBreakpoint(BreakpointTypeFlags type, MemoryType memType, uint32_t start, uint32_t end, string condition = "")
	{
		static uint32_t id = 0;
		Breakpoint bp;
		memset((void*)&bp, 0, sizeof(bp));
		bp._id = id++;
		bp._cpuType = Main;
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

	void RunTo(uint32_t addr)
	{
		RunTo(CreateBreakpoint(BreakpointTypeFlags::Execute, Map, addr, addr));
		ExpectPc(addr, "breakpoint");
	}

	vector<StackFrameInfo> GetCallstack()
	{
		vector<StackFrameInfo> frames(512);
		uint32_t size = 0;
		_debugger->GetCallstackManager(Main)->GetCallstack(frames.data(), size);
		frames.resize(size);
		return frames;
	}

	static bool IsFrame(const StackFrameInfo& frame, uint32_t source, uint32_t target, uint32_t returnAddress)
	{
		return frame.Source == source && frame.Target == target && frame.Return == returnAddress;
	}

	void CheckSteps()
	{
		RunTo(Get(CallFunction));
		Step(1, StepType::Step);
		ExpectPc(Get(CallFunction) + 4, "delay slot of JAL");
		Step(1, StepType::Step);
		ExpectPc(Get(Function), "step into JAL");
		Expect(GetRegister("A0") == 5 && (GetRegister("RA") & 0x1FFFFF) == Get(AfterCallFunction), "registers in the function");
		RunTo(Get(SubFunction));

		vector<StackFrameInfo> frames = GetCallstack();
		size_t count = frames.size();
		Expect(count >= 2 && IsFrame(frames[count - 1], Get(CallSub), Get(SubFunction), Get(AfterCallSub)), "call stack: last function");
		Expect(count >= 2 && IsFrame(frames[count - 2], Get(CallFunction), Get(Function), Get(AfterCallFunction)), "call stack: first function");

		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallSub), "step out");
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallFunction), "step out twice");
		Expect(GetCallstack().size() == count - 2, "call stack: size after the functions");
		Expect(GetRegister("V0") == 16, "result of the function");
		Done("steps in functions");

		RunTo(Get(CallFunction));
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallFunction), "step over JAL");
		RunTo(Get(CallFunction) + 4);
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallFunction), "step over from the delay slot");
		Step(1, StepType::Step);
		ExpectPc(Get(CallStack), "step");
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallStack), "step over a call that puts its argument on the stack");
		Expect(GetRegister("V0") == GetRegister("S0") + 2, "result of this function");
		RunTo(Get(CallStack));
		Step(2, StepType::Step);
		ExpectPc(Get(StackFunction), "step into JAL");
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallStack), "step out of this function");
		RunTo(Get(CallPointer));
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallPointer), "step over JALR");
		RunTo(Get(CallPointer));
		Step(2, StepType::Step);
		ExpectPc(Get(PointerFunction), "step into JALR");
		frames = GetCallstack();
		Expect(frames.size() == count - 1 && IsFrame(frames.back(), Get(CallPointer), Get(PointerFunction), Get(AfterCallPointer)), "call stack: JALR");
		//A function of 2 instructions
		Step(2, StepType::Step);
		ExpectPc(Get(AfterCallPointer), "after this function");
		Expect(GetCallstack().size() == count - 2, "call stack after this function");
		//BLTZAL that doesn't jump
		RunTo(Get(NotTakenCall));
		Step(2, StepType::Step);
		ExpectPc(Get(AfterNotTakenCall), "after a call that isn't made");
		Expect(GetCallstack().size() == count - 2, "call stack after a call that isn't made");
		RunTo(Get(NotTakenCall));
		uint32_t loop = GetRegister("S0");
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterNotTakenCall), "step over a call that isn't made");
		Expect(GetRegister("S0") == loop, "step over a call that isn't made: ran " + std::to_string(GetRegister("S0") - loop) + " times more");
		Done("steps over calls");

		//A function that calls itself: the end of the call in the first level isn't the end of the calls in the next ones
		RunTo(Get(CallRecursive));
		count = GetCallstack().size();
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallRecursive), "step over the first call");
		Expect(GetRegister("V0") == 15 && GetCallstack().size() == count, "result of the first call");
		RunTo(Get(CallSelf));
		uint32_t sp = GetRegister("SP");
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallSelf), "step over the second call");
		Expect(GetRegister("SP") == sp && GetRegister("V0") == 10, "level after the second call");
		RunTo(Get(CallRecursive));
		for(int i = 0; i < 3; i++) {
			RunTo(Get(CallSelf));
		}
		sp = GetRegister("SP");
		Expect(GetCallstack().size() == count + 3, "size of the call stack in the third level: " + std::to_string(GetCallstack().size()));
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallSelf), "step out of the third level");
		Expect(GetRegister("SP") == sp + 24, "second level");
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallSelf), "step out of the second level");
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallRecursive), "step out of the first level");
		Done("function that calls itself");

		RunTo(Get(CallTrap));
		Step(1, StepType::Step);
		ExpectPc(Vector, "step into SYSCALL");
		frames = GetCallstack();
		Expect(frames.size() > 0 && frames.back().Flags == StackFrameFlags::Irq && frames.back().Target == Vector && frames.back().Return == Get(AfterCallTrap), "call stack in SYSCALL");
		RunTo(Get(HandleTrap));
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallTrap), "step out of SYSCALL");
		Expect(GetRegister("S3") == 1 && GetCallstack().size() == count, "result of SYSCALL");
		RunTo(Get(CallTrap));
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallTrap), "step over SYSCALL");
		Expect(GetRegister("S3") == 1, "result of SYSCALL, step over");

		RunTo(Get(HandleVblank));
		frames = GetCallstack();
		Expect(frames.size() > 0 && frames.back().Flags == StackFrameFlags::Irq && frames.back().Target == Vector, "call stack: interrupt");
		uint32_t returnAddress = frames.empty() ? 0 : frames.back().Return;
		size_t interruptedCount = frames.size() - 1;
		Step(1, StepType::StepOut);
		ExpectPc(returnAddress, "step out of the interrupt");
		Expect(GetCallstack().size() == interruptedCount, "call stack after the interrupt");
		_debugger->Step(Main, 1, StepType::RunToIrq);
		WaitForBreak();
		ExpectPc(Vector, "run to the interrupt");
		Done("exceptions and interrupts");
	}

	void CheckInterruptedCalls()
	{
		//Find interrupts between a call and its delay slot (the call is made again after them), between the delay slot and the function, and
		//at the end of the function
		RunTo(Get(Loop));
		size_t count = GetCallstack().size();
		uint32_t period = 1511;
		WriteRam(TimerPeriod, period);
		std::map<uint32_t, bool> found = { { Get(CallSub), false }, { Get(SubFunction), false }, { Get(AfterCallSub), false }, { Get(CallTrap), false }, { Get(AfterCallTrap), false } };
		int interrupts = 0;
		SetBreakpoints({ CreateBreakpoint(BreakpointTypeFlags::Execute, Map, Get(HandleTimer), Get(HandleTimer)) });
		auto isFound = [&](std::pair<uint32_t, bool> item) { return item.second; };
		for(; interrupts < 3000 && !std::all_of(found.begin(), found.end(), isFound); interrupts++) {
			_debugger->Run();
			if(!WaitForBreak()) {
				break;
			}
			if(interrupts % 50 == 49) {
				period = 1511 + (period - 1511 + 1) % 200;
				WriteRam(TimerPeriod, period);
			}

			vector<StackFrameInfo> frames = GetCallstack();
			uint32_t returnAddress = frames.empty() ? 0 : frames.back().Return;
			auto place = found.find(returnAddress);
			if(place == found.end() || place->second) {
				continue;
			}
			place->second = true;
			string name = "interrupt at " + HexUtilities::ToHex32(returnAddress);
			Expect(frames.back().Flags == StackFrameFlags::Irq, name + ": type of the last function");
			if(returnAddress == Get(SubFunction)) {
				Expect(frames.size() >= 2 && IsFrame(frames[frames.size() - 2], Get(CallSub), Get(SubFunction), Get(AfterCallSub)), name + ": function before the interrupt");
			} else if(returnAddress == Get(CallSub) || returnAddress == Get(AfterCallSub)) {
				Expect(frames.size() >= 2 && IsFrame(frames[frames.size() - 2], Get(CallFunction), Get(Function), Get(AfterCallFunction)), name + ": function before the interrupt");
			}
			Step(1, StepType::StepOut);
			ExpectPc(returnAddress, name + ": step out of the interrupt");
			Expect(GetCallstack().size() == frames.size() - 1, name + ": size of the call stack");
			if(returnAddress == Get(SubFunction)) {
				Step(1, StepType::StepOut);
				ExpectPc(Get(AfterCallSub), name + ": step out of the function");
			}
			SetBreakpoints({ CreateBreakpoint(BreakpointTypeFlags::Execute, Map, Get(HandleTimer), Get(HandleTimer)) });
		}
		SetBreakpoints({});
		for(auto [address, isDone] : found) {
			Expect(isDone, "no interrupt at " + HexUtilities::ToHex32(address) + " (" + std::to_string(interrupts) + " interrupts)");
		}
		WriteRam(TimerPeriod, 0);
		RunTo(Get(Loop));
		RunTo(Get(Loop));
		Expect(GetCallstack().size() == count, "size of the call stack: " + std::to_string(GetCallstack().size()) + ", expected " + std::to_string(count));
		Done("interrupts between a call and its function");
	}

	void CheckMemoryBreakpoints()
	{
		struct Case
		{
			const char* Name;
			BreakpointTypeFlags Type;
			MemoryType MemType;
			uint32_t Address;
			uint32_t Pc; //0: anywhere
			MemoryOperationType Operation;
			uint32_t OperationAddress;
		};
		constexpr BreakpointTypeFlags read = BreakpointTypeFlags::Read;
		constexpr BreakpointTypeFlags write = BreakpointTypeFlags::Write;
		uint32_t stack = GetRegister("SP") & 0x1FFFFF;
		vector<Case> cases = {
			{ "write in the work RAM", write, Map, Counter, Get(StoreCounter), MemoryOperationType::Write, Counter },
			{ "read in the work RAM, last byte of a value", read, Map, Counter + 3, Get(LoadCounter), MemoryOperationType::Read, Counter },
			{ "write in the work RAM (memory type)", write, MemoryType::PsxWorkRam, Counter, Get(StoreCounter), MemoryOperationType::Write, Counter },
			{ "argument on the stack, in a delay slot", write, Map, stack + 16, Get(CallStack) + 4, MemoryOperationType::Write, stack + 16 },
			{ "SB", write, Map, Counter + 0x21, Get(StoreByte), MemoryOperationType::Write, Counter + 0x21 },
			{ "SH, second byte", write, Map, Counter + 0x27, Get(StoreHalf), MemoryOperationType::Write, Counter + 0x26 },
			{ "SWL, second byte of 3", write, Map, Counter + 0x31, Get(StoreLeft), MemoryOperationType::Write, Counter + 0x31 },
			{ "SWR, last byte of 3", write, Map, Counter + 0x37, Get(StoreRight), MemoryOperationType::Write, Counter + 0x37 },
			{ "LWL", read, Map, Counter + 0x32, Get(LoadLeft), MemoryOperationType::Read, Counter + 0x30 },
			{ "SWC2", write, Map, Counter + 0x40, Get(StoreGte), MemoryOperationType::Write, Counter + 0x40 },
			{ "scratchpad", write, Map, Hardware + 0x10, Get(StoreScratchpad), MemoryOperationType::Write, Hardware + 0x10 },
			{ "scratchpad (memory type)", write, MemoryType::PsxScratchpad, 0x12, Get(StoreScratchpad), MemoryOperationType::Write, Hardware + 0x10 },
			{ "register of the interrupts", write, Map, Hardware + 0x1070, Get(HandleVblank) + 4, MemoryOperationType::Write, Hardware + 0x1070 },
			{ "register of the DMA", write, Map, Hardware + 0x10E8, Get(StartDma), MemoryOperationType::Write, Hardware + 0x10E8 },
			{ "write of the DMA", write, Map, DmaTarget + 8, 0, MemoryOperationType::DmaWrite, DmaTarget + 8 },
			{ "write of the DMA (memory type)", write, MemoryType::PsxWorkRam, DmaTarget, 0, MemoryOperationType::DmaWrite, DmaTarget },
			{ "read of the DMA", read, Map, DmaSource + 4, 0, MemoryOperationType::DmaRead, DmaSource + 4 },
		};

		for(Case& test : cases) {
			if(test.Pc == Get(LoadCounter)) {
				RunTo(Get(StoreCounter));
			}
			RunTo(CreateBreakpoint(test.Type, test.MemType, test.Address, test.Address));
			if(test.Pc) {
				ExpectPc(test.Pc, test.Name);
			}
			MemoryOperationInfo operation = _debugger->GetInstructionProgress(Main).LastMemOperation;
			Expect(operation.Type == test.Operation, string(test.Name) + ": type of access " + std::to_string((int)operation.Type));
			Expect(operation.Address == test.OperationAddress, string(test.Name) + ": address " + HexUtilities::ToHex32(operation.Address));
		}

		//The debugger doesn't see the instructions that it already knows (see PsxInstructionNeeds), except when something has changed while it
		//was stopped by an access
		for(int i = 0; i < 3; i++) {
			RunTo(CreateBreakpoint(write, Map, Counter, Counter));
			uint32_t loop = GetRegister("S0");
			RunTo(Get(LoadCounter) + 4);
			ExpectPc(Get(LoadCounter) + 4, "breakpoint added at the second instruction after an access");
			Expect(GetRegister("S0") == loop, "breakpoint added after an access: " + std::to_string(GetRegister("S0") - loop) + " loops later");
			RunTo(CreateBreakpoint(write, Map, Counter, Counter));
			Step(1, StepType::Step);
			ExpectPc(Get(LoadCounter), "step after an access");
			RunTo(CreateBreakpoint(write, Map, Counter, Counter));
			loop = GetRegister("S0");
			Step(4, StepType::Step);
			ExpectPc(Get(CallFunction), "4 steps after an access");
			Step(1, StepType::StepOver);
			ExpectPc(Get(AfterCallFunction), "step over after an access");
			Expect(GetRegister("S0") == loop, "steps after an access: other loop");
		}
		Done("breakpoints on memory accesses");

		//The value is the number of loops
		uint32_t value = ReadRam(Counter) + 5;
		RunTo(CreateBreakpoint(write, Map, Counter, Counter, "value == " + std::to_string(value)));
		ExpectPc(Get(StoreCounter), "value of a write");
		Expect(GetRegister("S0") == value, "value of S0");
		value += 5;
		RunTo(CreateBreakpoint(BreakpointTypeFlags::Execute, Map, Get(CallFunction), Get(CallFunction), "s0 == " + std::to_string(value) + " && r16 == s0"));
		ExpectPc(Get(CallFunction), "value of a register");
		Expect(GetRegister("S0") == value, "value of S0");
		value += 3;
		RunTo(CreateBreakpoint(BreakpointTypeFlags::Execute, Map, Get(SubFunction), Get(SubFunction), "[$" + HexUtilities::ToHex32(0x80000000 + Counter) + "] == " + std::to_string(value & 0xFF) + " && ra == $" + HexUtilities::ToHex32(0x80000000 + Get(AfterCallSub))));
		Expect((GetRegister("S0") & 0xFF) == (value & 0xFF), "value in the memory");
		//The user types the addresses of the game, which are the ones that the application shows
		value += 3;
		string game = HexUtilities::ToHex32(0x80000000 + Counter);
		RunTo(CreateBreakpoint(write, Map, Counter, Counter + 3, "address == $" + game + " && value == " + std::to_string(value) + " && pc == $" + HexUtilities::ToHex32(0x80000000 + Get(StoreCounter)) + " && [$" + game + "] == [s1]"));
		ExpectPc(Get(StoreCounter), "address of the game");
		Expect(GetRegister("S0") == value, "address of the game: value");

		EvalResultType type;
		int64_t counter = ReadRam(Counter);
		auto evaluate = [&](string expression) { return _debugger->EvaluateExpression(expression, Main, type, false); };
		Expect(evaluate("[$" + game + "]") == (counter & 0xFF) && type == EvalResultType::Numeric, "[address]");
		Expect(evaluate("{$" + game + "}") == (counter & 0xFFFF), "{address}");
		Expect(evaluate("#[$" + game + "]") == counter || evaluate("{$" + game + "} | ({$" + game + " + 2} << 16)") == counter, "32 bits");
		Expect(evaluate("{s1 + $20000000}") == (counter & 0xFFFF), "{register}, address without the cache");
		Expect(evaluate("{$" + HexUtilities::ToHex(Counter) + "}") == (counter & 0xFFFF), "{address without its first digit}");
		Expect(evaluate(":$" + game) == Counter, ":address");
		Expect(evaluate("oppc") == 0x80000000 + (int64_t)Get(StoreCounter), "oppc: " + HexUtilities::ToHex((uint64_t)evaluate("oppc")));
		Expect(evaluate("[$90000000]") == 0 && evaluate("[$FFFE0130]") == 0, "addresses without a memory");
		PsxCpuState state = GetState();
		Expect(evaluate("mac0") == state.GteData[24] && evaluate("sr") == state.SR && evaluate("hi") == state.HI && evaluate("trx") == state.GteControl[5], "coprocessors");

		//Labels are the addresses that games use, too
		_debugger->GetLabelManager()->SetLabel(Counter, MemoryType::PsxWorkRam, "MyCounter", "");
		Expect(evaluate("s1 == MyCounter") == 1 && evaluate("{MyCounter}") == (counter & 0xFFFF), "label");
		RunTo(CreateBreakpoint(write, Map, 0, DebugUtilities::PsxHardwarePosition - 1, "address == MyCounter"));
		ExpectPc(Get(StoreCounter), "label in a condition");
		_debugger->GetLabelManager()->SetLabel(Counter, MemoryType::PsxWorkRam, "", "");
		Done("breakpoints with a condition");
	}

	struct Position
	{
		uint32_t R[32];
		uint32_t Special[6]; //HI, LO, PC, SR, CAUSE, EPC
		uint32_t Gte[64];
		uint64_t Clock;
		uint32_t LoadRegister;
		uint32_t LoadValue;
		uint32_t Scanline;
		uint32_t Cycle;

		bool operator==(const Position& other) const { return memcmp(this, &other, sizeof(Position)) == 0; }
	};

	Position GetPosition()
	{
		Position position;
		memset(&position, 0, sizeof(position));
		PsxState state = _test.Console->GetState();
		memcpy(position.R, state.Cpu.R, sizeof(position.R));
		uint32_t special[] = { state.Cpu.HI, state.Cpu.LO, state.Cpu.PC, state.Cpu.SR, state.Cpu.CAUSE, state.Cpu.EPC };
		memcpy(position.Special, special, sizeof(special));
		memcpy(position.Gte, state.Cpu.GteData, sizeof(state.Cpu.GteData));
		memcpy(position.Gte + 32, state.Cpu.GteControl, sizeof(state.Cpu.GteControl));
		position.Clock = state.Cpu.CycleCount;
		position.LoadRegister = state.Cpu.LoadRegister;
		position.LoadValue = state.Cpu.LoadValue;
		position.Scanline = state.Ppu.Scanline;
		position.Cycle = state.Ppu.Cycle;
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
		const char* special[] = { "HI", "LO", "PC", "SR", "CAUSE", "EPC" };
		for(int i = 0; i < 6; i++) {
			add(special[i], actual.Special[i], expected.Special[i]);
		}
		for(int i = 0; i < 32; i++) {
			add(PsxDisUtils::GetRegisterName(i), actual.R[i], expected.R[i]);
		}
		for(int i = 0; i < 64; i++) {
			add(PsxDisUtils::GetGteName(i & 0x1F, i >= 32), actual.Gte[i], expected.Gte[i]);
		}
		add("clock", actual.Clock, expected.Clock);
		add("load register", actual.LoadRegister, expected.LoadRegister);
		add("load value", actual.LoadValue, expected.LoadValue);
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
		RunTo(Get(CallFunction));
		uint32_t frame = _test.Emu.GetFrameCount();
		Step(1, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_test.Emu.GetFrameCount() == frame + 1, "one frame");
		Step(3, StepType::PpuFrame, BreakSource::PpuStep);
		Expect(_test.Emu.GetFrameCount() == frame + 4, "three frames");

		RunTo(Get(CallFunction));
		Position start = GetPosition();
		Step(1, StepType::PpuScanline, BreakSource::PpuStep);
		Position end = GetPosition();
		uint64_t clocks = end.Clock - start.Clock;
		Expect(clocks >= PsxCore::ClocksPerLine && clocks < PsxCore::ClocksPerLine + 50, "one line: " + std::to_string(clocks) + " clocks");
		Expect(end.Scanline == (start.Scanline + 1) % 263 && std::abs((int)end.Cycle - (int)start.Cycle) < 90, "line " + std::to_string(end.Scanline) + ", " + std::to_string(end.Cycle) + " after line " + std::to_string(start.Scanline) + ", " + std::to_string(start.Cycle));
		start = end;
		Step(110, StepType::PpuStep, BreakSource::PpuStep);
		clocks = GetPosition().Clock - start.Clock;
		Expect(clocks >= 70 && clocks < 120, "110 dots: " + std::to_string(clocks) + " clocks");
		for(int target : { 100, 100, 224, 0 }) {
			Step(target, StepType::SpecificScanline, BreakSource::PpuStep);
			Position position = GetPosition();
			Expect(position.Scanline == (uint32_t)target && position.Cycle < 120, "line " + std::to_string(target) + ": " + std::to_string(position.Scanline) + ", " + std::to_string(position.Cycle));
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
		RunTo(Get(Function));
		PsxCpuState state = GetState();
		state.R[4] = 1000;
		state.LO = 0x12345678;
		state.GteData[24] = 0x01020304;
		state.GteControl[5] = 0x00001234;
		_debugger->SetCpuState(state, Main);
		PsxCpuState newState = GetState();
		Expect(newState.R[4] == 1000 && newState.LO == 0x12345678 && newState.GteData[24] == 0x01020304 && newState.GteControl[5] == 0x1234 && GetPc() == Get(Function), "registers");
		RunTo(Get(AfterCallSub));
		Expect(GetRegister("V0") == 1011, "result with another value");

		//Next instruction, also from a delay slot: the jump isn't made then
		RunTo(Get(Loop));
		_debugger->SetProgramCounter(Main, Get(CallSub));
		ExpectPc(Get(CallSub), "next instruction");
		Expect(GetState().PC == (0x80000000 | Get(CallSub)), "next instruction, address of the processor: " + HexUtilities::ToHex32(GetState().PC));
		Step(2, StepType::Step);
		ExpectPc(Get(SubFunction), "after the next instruction");
		RunTo(Get(AfterCallSub));
		_debugger->SetProgramCounter(Main, Get(Loop));
		RunTo(Get(CallFunction) + 4);
		_debugger->SetProgramCounter(Main, Get(Loop) + 4);
		ExpectPc(Get(Loop) + 4, "next instruction from a delay slot");
		Step(1, StepType::Step);
		ExpectPc(Get(Loop) + 8, "after this instruction");
		RunTo(Get(Loop));
		Done("changing registers and the next instruction");
	}

	void CheckCodeChanges()
	{
		//"addiu v0,v0,1" in the function is replaced while the processor is stopped just before it, or before the instructions before
		uint32_t addr = Get(SubFunction) + 4;
		for(uint32_t stop : { addr, addr - 4, Get(CallSub), Get(Loop) }) {
			for(uint8_t value : { 0x20, 0x01 }) {
				RunTo(stop);
				_debugger->GetMemoryDumper()->SetMemoryValue(value == 0x20 ? MemoryType::PsxWorkRam : Map, addr, value);
				if(stop != addr) {
					RunTo(addr);
				}
				uint32_t before = GetRegister("V0");
				RunTo(Get(AfterCallSub));
				Expect(GetRegister("V0") == before + value, "new instruction: " + std::to_string(GetRegister("V0") - before) + ", expected " + std::to_string(value));
			}
		}
		Done("changing the program");
	}

	vector<Position> RecordSteps()
	{
		vector<Position> positions;
		for(int i = 0; i < 60; i++) {
			Step(1 + i % 5, StepType::Step);
			positions.push_back(GetPosition());
		}
		for(int i = 0; i < 3; i++) {
			Step(1, StepType::PpuFrame);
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
		//The processor runs the same instructions after loading a state that was saved in the middle of a frame. (A part of the coprocessor's
		//registers and the value that is being loaded into a register are in the state, too.)
		for(uint32_t address : { Get(CallSub), Get(CallSub) + 4, Get(SubFunction), Get(AfterCallSub) + 4, Get(HandleVblank), Get(CallTrap), Get(StoreGte), Get(StartDma) + 4 }) {
			RunTo(address);
			stringstream saved;
			_test.Emu.GetSaveStateManager()->SaveState(saved);
			Position start = GetPosition();
			Expect((start.Special[2] & 0x1FFFFF) == address, "position after saving the state");

			vector<Position> positions = RecordSteps();
			uint32_t memory = GetRamChecksum(_test);
			for(int i = 0; i < 2; i++) {
				if(i == 1) {
					//Load it while the console is stopped at the end of a frame, then in the middle of a frame
					RunTo(Get(StackFunction));
				}
				Expect(LoadState(saved), "state loaded");
				WaitForBreak();
				ExpectPosition(GetPosition(), start, "position after loading the state (" + HexUtilities::ToHex32(address) + ")");
				ExpectSame(RecordSteps(), positions);
				Expect(GetRamChecksum(_test) == memory, "memory after 3 frames");
			}
		}
		Done("states saved in the middle of a frame");
	}

	void CheckOneWindow()
	{
		//A state that was saved in the middle of a frame is loaded without the debugger's window
		RunTo(Get(CallSub) + 4);
		stringstream saved;
		_test.Emu.GetSaveStateManager()->SaveState(saved);
		Position start = GetPosition();
		Step(2, StepType::PpuFrame);
		Position end = GetPosition();
		uint32_t memory = GetRamChecksum(_test);

		for(int i = 0; i < 2; i++) {
			_test.OpenDebuggerWindow(i == 1);
			Step(1, StepType::PpuFrame);
			Expect(LoadState(saved), "state loaded");
			ExpectPosition(GetPosition(), start, "position after loading the state");
			Step(2, StepType::PpuFrame);
			ExpectPosition(GetPosition(), end, "position after 2 frames");
			Expect(GetRamChecksum(_test) == memory, "memory after 2 frames");
		}

		//The window is opened while the game is stopped at the end of a frame: the next instruction is shown
		_test.OpenDebuggerWindow(false);
		Step(1, StepType::PpuFrame);
		for(uint32_t address = Get(Loop); address < Get(EndHandler) + 24; address += 4) {
			_debugger->GetDisassembler()->InvalidateCache({ (int32_t)address, MemoryType::PsxWorkRam }, Main);
		}
		uint32_t pc = GetPc();
		vector<CodeLineData> lines(1);
		uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(Main, pc, lines.data(), 1);
		Expect(lineCount == 1 && lines[0].Address == (int32_t)pc && lines[0].OpSize == 4, "next instruction: " + HexUtilities::ToHex32(pc) + ", line " + HexUtilities::ToHex32(lines[0].Address));
		_test.OpenDebuggerWindow(true);
		Step(1, StepType::PpuFrame);
		RunTo(Get(CallFunction));
		Done("window opened and closed");
	}

	void CheckStepBack()
	{
		_test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 300;
		_debugger->Run();
		uint32_t frame = _test.Emu.GetFrameCount();
		WaitFor([&]() { return _test.Emu.GetFrameCount() > frame + 70; });

		Expect(_debugger->GetDebuggerFeatures(Main).StepBack, "step back is available");
		for(uint32_t address : { Get(CallFunction), Get(CallTrap), Get(StartDma) }) {
			RunTo(address);
			vector<Position> positions;
			for(int i = 0; i < 20; i++) {
				positions.push_back(GetPosition());
				Step(1, StepType::Step);
			}
			auto start = std::chrono::steady_clock::now();
			for(int i = 19; i >= 0; i--) {
				Step((int)StepBackType::Instruction, StepType::StepBack);
				Position position = GetPosition();
				if(!(position == positions[i])) {
					ExpectPosition(position, positions[i], "step back to instruction " + std::to_string(i));
					break;
				}
			}
			if(address == Get(CallFunction)) {
				double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
				std::cout << "     one step back: " << seconds / 20 * 1000 << " ms\n";
			}
			Step(1, StepType::Step);
			ExpectPosition(GetPosition(), positions[1], "step after the steps back");
		}

		//Stopped by an access, in the middle of an instruction
		for(int i = 0; i < 3; i++) {
			RunTo(Get(CallFunction));
			RunTo(CreateBreakpoint(BreakpointTypeFlags::Write, Map, Counter, Counter));
			ExpectPc(Get(StoreCounter), "access");
			uint32_t loop = GetRegister("S0");
			Position access = GetPosition();
			Step((int)StepBackType::Instruction, StepType::StepBack);
			ExpectPc(Get(Loop), "step back from an access");
			Expect(GetRegister("S0") == loop - 1, "step back from an access: S0 is " + HexUtilities::ToHex32(GetRegister("S0")) + ", before " + HexUtilities::ToHex32(loop));
			Step(1, StepType::Step);
			ExpectPosition(GetPosition(), access, "position of an access");
		}

		frame = _test.Emu.GetFrameCount();
		RunTo(Get(Loop));
		Step((int)StepBackType::Frame, StepType::StepBack);
		uint32_t newFrame = _test.Emu.GetFrameCount();
		Expect(newFrame + 2 >= frame && newFrame <= frame, "one frame back");

		//Without the debugger's window (e.g. from the trace logger, while nothing is logged)
		_test.OpenDebuggerWindow(false);
		Step(2, StepType::PpuFrame);
		uint64_t clock = GetPosition().Clock;
		Step((int)StepBackType::Instruction, StepType::StepBack);
		uint64_t newClock = GetPosition().Clock;
		Expect(newClock < clock && newClock > clock - PsxCore::ClocksPerLine, "step back from the end of a frame: " + std::to_string(newClock) + ", before " + std::to_string(clock));
		_test.OpenDebuggerWindow(true);
		Step(1, StepType::PpuFrame);
		_test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 0;
		Done("step back");
	}

	void CheckViews()
	{
		//Trace logger
		RunTo(Get(StoreCounter));
		unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
		options->Enabled = true;
		strcpy(options->Format, "[PC,h] [Disassembly][EffectiveAddress] [MemoryValue,h] | S0 [S0,8h] R17 [R17,8h] LO [LO,8h]");
		_debugger->GetTraceLogger(Main)->SetOptions(*options);
		_debugger->ClearExecutionTrace();
		string number = HexUtilities::ToHex32(GetRegister("S0"));
		string suffix = " | S0 " + number + " R17 80110000 LO " + HexUtilities::ToHex32(GetState().LO);
		RunTo(Get(CallFunction));
		vector<TraceRow> rows(20);
		uint32_t rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 20);
		options->Enabled = false;
		_debugger->GetTraceLogger(Main)->SetOptions(*options);

		//The last rows are returned first. The values are those of the memory when the rows are read.
		auto getPc = [&](uint32_t offset) { return HexUtilities::ToHex32(0x80000000 + Get(StoreCounter) + offset) + " "; };
		vector<string> expected = {
			getPc(0) + "SW S0, (S1) [$80110000] = $" + number + suffix,
			getPc(4) + "LW S2, (S1) [$80110000] = $" + number + suffix,
			getPc(8) + "LI A0, #$5 " + suffix,
			getPc(12) + "MOVE S4, S2 " + suffix,
		};
		Expect(rowCount == expected.size(), "number of rows in the trace: " + std::to_string(rowCount));
		for(size_t i = 0; i < std::min<size_t>(rowCount, expected.size()); i++) {
			string text = rows[rowCount - 1 - i].LogOutput;
			Expect(text == expected[i], "trace: " + text + ", expected " + expected[i]);
			Expect(rows[rowCount - 1 - i].ProgramCounter == Get(StoreCounter) + i * 4, "address in the trace: " + HexUtilities::ToHex32(rows[rowCount - 1 - i].ProgramCounter));
		}

		//Complete frames with the trace logger
		options->Enabled = true;
		_debugger->GetTraceLogger(Main)->SetOptions(*options);
		auto start = std::chrono::steady_clock::now();
		Step(20, StepType::PpuFrame);
		double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		options->Enabled = false;
		_debugger->GetTraceLogger(Main)->SetOptions(*options);
		start = std::chrono::steady_clock::now();
		Step(20, StepType::PpuFrame);
		double normalSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		std::cout << "     frames per second with the debugger's window: " << 20 / normalSeconds << ", with the trace logger: " << 20 / seconds << "\n";
		Done("trace logger");

		//Disassembly
		vector<CodeLineData> lines(12);
		auto getLines = [&](uint32_t addr) {
			vector<string> text;
			uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(Main, addr, lines.data(), 12);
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
				Expect(line == expectedText[i], "disassembly: " + line + ", expected " + expectedText[i]);
			}
		};
		auto getAddress = [&](uint32_t position) { return HexUtilities::ToHex32(0x80000000 + position); };
		expectLines(getLines(Get(CallSub)), {
															HexUtilities::ToHex32(Get(CallSub)) + " JAL $" + getAddress(Get(SubFunction)),
															HexUtilities::ToHex32(Get(CallSub) + 4) + " ADDIU A0, A0, #$A",
															HexUtilities::ToHex32(Get(CallSub) + 8) + " LW RA, #$10(SP)",
															HexUtilities::ToHex32(Get(CallSub) + 12) + " NOP",
															HexUtilities::ToHex32(Get(CallSub) + 16) + " JR RA",
															HexUtilities::ToHex32(Get(CallSub) + 20) + " ADDIU SP, SP, #$18",
														});
		_debugger->GetLabelManager()->SetLabel(Get(SubFunction), MemoryType::PsxWorkRam, "MyFunction", "");
		expectLines(getLines(Get(CallSub)), { HexUtilities::ToHex32(Get(CallSub)) + " JAL MyFunction" });
		_debugger->GetLabelManager()->SetLabel(Get(SubFunction), MemoryType::PsxWorkRam, "", "");

		//The code ends after the delay slot of a return instruction, what comes next aren't instructions
		uint32_t lastInstruction = Get(CallSub) + 20;
		uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(Main, lastInstruction, lines.data(), 12);
		Expect(lineCount == 12 && lines[0].Address == (int32_t)lastInstruction && lines[0].OpSize == 4, "end of a function: last instruction");
		Expect((lines[1].Flags & (LineFlags::BlockEnd | LineFlags::Empty)) == (LineFlags::BlockEnd | LineFlags::Empty), "end of a function: no empty line");
		for(uint32_t i = 1; i < lineCount && lines[i].Address < (int32_t)Get(SubFunction); i++) {
			Expect(lines[i].OpSize == 0, "end of a function: " + HexUtilities::ToHex32(lines[i].Address) + " " + (char*)lines[i].Text);
		}

		//Values of the memory beside the instructions
		_test.Emu.GetSettings()->GetDebugConfig().ShowMemoryValues = true;
		RunTo(Get(StoreCounter));
		lines = {};
		lines.resize(12);
		_debugger->GetDisassembler()->GetDisassemblyOutput(Main, Get(StoreCounter), lines.data(), 12);
		for(uint32_t offset : { 0, 4 }) {
			auto line = std::find_if(lines.begin(), lines.end(), [&](CodeLineData& data) { return data.Address == (int32_t)(Get(StoreCounter) + offset) && data.OpSize == 4; });
			Expect(line != lines.end(), "disassembly with values: line not found");
			if(line != lines.end()) {
				Expect(
					line->EffectiveAddress.Address == Counter && line->EffectiveAddress.ValueSize == 4 && line->Value == ReadRam(Counter),
					"disassembly with values: [" + HexUtilities::ToHex32((uint32_t)line->EffectiveAddress.Address) + "] = " + HexUtilities::ToHex32(line->Value));
			}
		}
		_test.Emu.GetSettings()->GetDebugConfig().ShowMemoryValues = false;

		//Code that is replaced without the processor (like by a save state) isn't shown any more
		uint32_t offset = Get(SubFunction) + 4;
		_test.WriteRaw(MemoryType::PsxWorkRam, offset, 0x33);
		RunTo(Get(SubFunction) + 4);
		expectLines(getLines(offset), { HexUtilities::ToHex32(offset) + " ADDIU V0, V0, #$33" });
		_test.WriteRaw(MemoryType::PsxWorkRam, offset, 0x01);
		RunTo(Get(SubFunction) + 4);
		expectLines(getLines(offset), { HexUtilities::ToHex32(offset) + " ADDIU V0, V0, #$1" });
		Done("disassembly");

		//Profiler
		_debugger->GetCallstackManager(Main)->GetProfiler()->Reset();
		uint32_t loops = ReadRam(Counter);
		uint64_t clocks = GetPosition().Clock;
		Step(3, StepType::PpuFrame);
		loops = ReadRam(Counter) - loops;
		clocks = GetPosition().Clock - clocks;
		vector<ProfiledFunction> functions(100000);
		uint32_t functionCount = 0;
		_debugger->GetCallstackManager(Main)->GetProfiler()->GetProfilerData(functions.data(), functionCount);
		auto getCalls = [&](uint32_t address) -> uint64_t {
			for(uint32_t i = 0; i < functionCount; i++) {
				if(functions[i].Address.Address == (int32_t)address && functions[i].Address.Type == MemoryType::PsxWorkRam) {
					return functions[i].CallCount;
				}
			}
			return 0;
		};
		auto near = [](uint64_t a, uint64_t b) { return a + 1 >= b && b + 1 >= a; };
		Expect(loops > 100 && near(getCalls(Get(Function)), loops) && near(getCalls(Get(SubFunction)), loops) && near(getCalls(Get(PointerFunction)), loops), "calls: " + std::to_string(getCalls(Get(Function))) + ", expected " + std::to_string(loops));
		//Each clock belongs to one function
		uint64_t total = 0;
		for(uint32_t i = 0; i < functionCount; i++) {
			total += functions[i].ExclusiveCycles;
			Expect(functions[i].CallCount == 0 || (functions[i].MinCycles <= functions[i].MaxCycles && functions[i].MaxCycles < clocks), "clocks of the function " + HexUtilities::ToHex32(functions[i].Address.Address) + ": " + std::to_string(functions[i].MinCycles) + " to " + std::to_string(functions[i].MaxCycles));
		}
		Expect(total == clocks, "clocks of all the functions: " + std::to_string(total) + ", expected " + std::to_string(clocks));
		Expect(getCalls(Get(RecursiveFunction)) + 6 >= loops * 6 && getCalls(Get(RecursiveFunction)) <= (loops + 1) * 6, "calls of the function that calls itself: " + std::to_string(getCalls(Get(RecursiveFunction))));
		Done("profiler");
	}

	void CheckMemoryMap()
	{
		//The debugger's window shows what comes next in the memory map until it is full: every memory can be in it, and the parts without any
		constexpr uint32_t lineCount = 60;
		vector<CodeLineData> lines(lineCount);
		Disassembler* disassembler = _debugger->GetDisassembler();
		DebugConfig& cfg = _test.Emu.GetSettings()->GetDebugConfig();
		cfg.ShowMemoryValues = true;

		uint32_t mapSize = _debugger->GetMemoryDumper()->GetMemorySize(Map);
		Expect(mapSize == DebugUtilities::PsxMemorySize, "size of the memory map");
		std::set<uint32_t> addresses = { 0, 4, mapSize / 2, mapSize - 0x20000, mapSize - 4, GetPc() };
		for(MemoryType type : { MemoryType::PsxWorkRam, MemoryType::PsxScratchpad, MemoryType::PsxBootRom }) {
			uint32_t size = _debugger->GetMemoryDumper()->GetMemorySize(type);
			for(uint32_t offset : { 0u, size / 2, size - 4 }) {
				AddressInfo info = _debugger->GetRelativeAddress({ (int32_t)offset, type }, Main);
				Expect(info.Address >= 0 && info.Type == Map, "address in the memory map");
				addresses.insert(info.Address);
				addresses.insert(info.Address >= 0x100 ? info.Address - 0x100 : 0);
			}
		}

		for(int option = 0; option < 4; option++) {
			cfg.ShowUnidentifiedData = option == 1;
			cfg.DisassembleUnidentifiedData = option >= 2;
			cfg.ShowJumpLabels = option == 3;
			for(uint32_t addr : addresses) {
				string name = DebugUtilities::AddressToHex(Main, addr) + ", options " + std::to_string(option);
				uint32_t count = disassembler->GetDisassemblyOutput(Main, addr, lines.data(), lineCount);
				Expect(count > 0 && (count == lineCount || lines[count - 1].Address >= (int32_t)(mapSize - 0x10000)), "lines at " + name + ": " + std::to_string(count));
				for(uint32_t i = 1; i < count; i++) {
					Expect(lines[i].Address >= lines[i - 1].Address, "order of the lines at " + name);
					Expect(lines[i].OpSize == 0 || (lines[i].Address & 0x03) == 0, "instruction at " + HexUtilities::ToHex32(lines[i].Address));
					if(option >= 2 && lines[i].OpSize > 0 && lines[i - 1].OpSize > 0) {
						Expect(
							lines[i].Address == lines[i - 1].Address + lines[i - 1].OpSize,
							"line after an instruction at " + name + ": " + HexUtilities::ToHex32(lines[i - 1].Address) + " " + (char*)lines[i - 1].Text + ", then " + HexUtilities::ToHex32(lines[i].Address));
					}
				}

				int32_t next = disassembler->GetDisassemblyRowAddress(Main, addr, 20);
				int32_t previous = disassembler->GetDisassemblyRowAddress(Main, addr, -20);
				Expect(next >= (int32_t)addr && next < (int32_t)mapSize && (next > (int32_t)addr || addr >= mapSize - 0x10000), "20 lines after " + name + ": " + HexUtilities::ToHex32(next));
				Expect(previous <= (int32_t)addr && previous >= 0 && (previous < (int32_t)addr || addr == 0), "20 lines before " + name + ": " + HexUtilities::ToHex32(previous));
			}
		}
		cfg.ShowUnidentifiedData = false;
		cfg.DisassembleUnidentifiedData = false;
		cfg.ShowJumpLabels = false;
		cfg.ShowMemoryValues = false;
		Done("disassembly of the complete memory map");

		//Search in the code
		DisassemblySearch* search = _debugger->GetDisassemblySearch();
		DisassemblySearchOptions options = {};
		string trapText = "syscall";
		int32_t trap = search->SearchDisassembly(Main, trapText.c_str(), 0x00010000, options);
		Expect(trap == (int32_t)Get(CallTrap), "search: " + HexUtilities::ToHex32(trap) + ", expected " + HexUtilities::ToHex32(Get(CallTrap)));
		options.SearchBackwards = true;
		trap = search->SearchDisassembly(Main, trapText.c_str(), Get(StoreByte), options);
		Expect(trap == (int32_t)Get(CallTrap), "search backwards: " + HexUtilities::ToHex32(trap));
		options.SearchBackwards = false;

		vector<CodeLineData> results(500);
		uint32_t resultCount = search->FindOccurrences(Main, trapText.c_str(), options, results.data(), (uint32_t)results.size());
		std::set<int32_t> found;
		for(uint32_t i = 0; i < resultCount; i++) {
			found.insert(results[i].Address);
		}
		Expect(found.size() == resultCount && found.count((int32_t)Get(CallTrap)) == 1, "find occurrences: " + std::to_string(resultCount));

		auto start = std::chrono::steady_clock::now();
		int32_t result = search->SearchDisassembly(Main, "this text is nowhere", 0x10000, options);
		double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		std::cout << "     search of the complete memory map: " << seconds << " s\n";
		Expect(result == -1, "search of a text that is nowhere: " + HexUtilities::ToHex32(result));

		//Places of the "Go to" menu
		DebuggerFeatures features = _debugger->GetDebuggerFeatures(Main);
		Expect(features.CpuVectorCount == 3, "places: " + std::to_string(features.CpuVectorCount));
		Expect(features.CpuVectors[0].Address == DebugUtilities::PsxBiosPosition && features.CpuVectors[1].Address == Vector && features.CpuVectors[2].Address == 0x10000, "addresses of the places");
		Done("search in the disassembly");
	}

	void CheckScripts()
	{
		//The script's window doesn't open the debugger's one: the processor's instructions are only given to the script
		_test.OpenDebuggerWindow(false);
		string script = R"lua(
			local loops, writes, reads, dma, scratchpad = 0, 0, 0, 0, 0
			local label = function(i) return emu.read32(0x80100000 + (32 + i) * 4, emu.memType.psxMemory) end
			local call = label(3)
			emu.addMemoryCallback(function() loops = loops + 1 end, emu.callbackType.exec, call, call, emu.cpuType.psx, emu.memType.psxMemory)
			emu.addMemoryCallback(function(address, value) writes = writes + 1 end, emu.callbackType.write, 0x110000, 0x110000, emu.cpuType.psx, emu.memType.psxWorkRam)
			emu.addMemoryCallback(function(address, value) reads = reads + 1 end, emu.callbackType.read, 0x80110000, 0x80110000, emu.cpuType.psx, emu.memType.psxMemory)
			emu.addMemoryCallback(function(address, value) dma = dma + 1 end, emu.callbackType.write, 0x80112004, 0x80112004, emu.cpuType.psx, emu.memType.psxMemory)
			emu.addMemoryCallback(function(address, value) scratchpad = scratchpad + 1 end, emu.callbackType.write, 0x1F800010, 0x1F800010, emu.cpuType.psx, emu.memType.psxMemory)

			local frames, start = 0, 0
			local read = function(offset) return emu.read32(offset, emu.memType.psxWorkRam) end
			emu.addEventCallback(function()
				frames = frames + 1
				if frames == 2 then
					loops, writes, reads, dma, scratchpad = 0, 0, 0, 0, 0
					start = read(0x110000)
				elseif frames == 8 then
					local state = emu.getState()
					local near = function(a, b) return math.abs(a - b) <= 1 end
					local count = read(0x110000) - start
					local ok = count > 100 and near(loops, count) and near(writes, count) and near(reads, count) and near(dma, count) and near(scratchpad, count)
					ok = ok and emu.read32(0x80110000, emu.memType.psxMemory) == read(0x110000)
					emu.log(string.format("RESULT %s %08X", tostring(ok), state["cpu.r17"]) .. string.format(" (%d %d %d %d %d %d)", count, loops, writes, reads, dma, scratchpad))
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
		Expect(log.find("RESULT true 80110000") != string::npos, "script: " + log);
		_test.OpenDebuggerWindow(true);
		Done("Lua script");
	}

public:
	DebuggerChecker(std::function<void(string, bool)> check) : _check(check) {}

	void Run(fs::path folder)
	{
		_test.Emu._isRunAheadFrame = false;
		if(!_test.Load(folder / "debug.exe", true)) {
			_check("debug.exe", false);
			return;
		}
		_debugger = _test.InitDebugger();
		_test.OpenDebuggerWindow(true);
		WaitFor([&]() { return ReadRam(Counter) > 1000; });

		CheckSteps();
		CheckInterruptedCalls();
		CheckMemoryBreakpoints();
		CheckTimeSteps();
		CheckChanges();
		CheckCodeChanges();
		CheckStates();
		CheckOneWindow();
		CheckStepBack();
		CheckViews();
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

//The debugger doesn't see the instructions that it already knows (see PsxInstructionNeeds). Its windows must still show the same as when it sees
//them all, which the trace logger needs.
class KnownInstructionChecker
{
private:
	static constexpr MemoryType _memories[] = { MemoryType::PsxWorkRam, MemoryType::PsxBootRom };

	struct Result
	{
		vector<vector<StackFrameInfo>> Frames; //Call stack at the end of each frame
		vector<ProfiledFunction> Functions;
		vector<AddressCounters> Counters[2];
		vector<string> Code;
		uint64_t Clock;
	};

	int _errors = 0;

	void Expect(bool condition, string message)
	{
		if(!condition && ++_errors <= 10) {
			std::cout << "  " << message << "\n";
		}
	}

	static bool GetResult(fs::path program, bool seeAll, Result& result)
	{
		fs::remove_all(FolderUtilities::GetSaveFolder());
		TestConsole test;
		if(!test.Load(program)) {
			return false;
		}
		test.Run(5);
		Debugger* debugger = test.InitDebugger();
		test.OpenDebuggerWindow(true);
		unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
		options->Enabled = seeAll;
		strcpy(options->Format, "[PC,h]");
		debugger->GetTraceLogger(CpuType::Psx)->SetOptions(*options);

		CallstackManager* callstack = debugger->GetCallstackManager(CpuType::Psx);
		for(int i = 0; i < 25; i++) {
			test.Run(1);
			vector<StackFrameInfo> frames(512);
			uint32_t size = 0;
			callstack->GetCallstack(frames.data(), size);
			frames.resize(size);
			result.Frames.push_back(frames);
		}

		uint32_t functionCount = 0;
		result.Functions.resize(100000);
		callstack->GetProfiler()->GetProfilerData(result.Functions.data(), functionCount);
		result.Functions.resize(functionCount);

		for(int i = 0; i < 2; i++) {
			uint32_t size = debugger->GetMemoryDumper()->GetMemorySize(_memories[i]);
			result.Counters[i].resize(size);
			debugger->GetMemoryAccessCounter()->GetAccessCounts(0, size, _memories[i], result.Counters[i].data());
		}

		vector<CodeLineData> lines(2000);
		for(uint32_t addr : { 0x80u, 0x10000u, 0x11000u, 0x12000u, DebugUtilities::PsxBiosPosition }) {
			uint32_t count = debugger->GetDisassembler()->GetDisassemblyOutput(CpuType::Psx, addr, lines.data(), (uint32_t)lines.size());
			for(uint32_t i = 0; i < count; i++) {
				result.Code.push_back(HexUtilities::ToHex32(lines[i].Address) + " " + (char*)lines[i].Text);
			}
		}
		result.Clock = test.Console->GetMasterClock();
		test.Emu.StopDebugger();
		return true;
	}

public:
	bool Run(fs::path program)
	{
		string name = program.filename().string();
		Result known;
		Result all;
		if(!GetResult(program, false, known) || !GetResult(program, true, all)) {
			return false;
		}

		Expect(known.Clock == all.Clock, name + ": clock");
		Expect(known.Code == all.Code, name + ": disassembly");
		for(size_t i = 0; i < all.Frames.size(); i++) {
			auto isSame = [](const StackFrameInfo& a, const StackFrameInfo& b) { return a.Source == b.Source && a.Target == b.Target && a.Return == b.Return && a.Flags == b.Flags; };
			bool ok = known.Frames[i].size() == all.Frames[i].size() && std::equal(all.Frames[i].begin(), all.Frames[i].end(), known.Frames[i].begin(), isSame);
			Expect(ok, name + ": call stack of frame " + std::to_string(i) + ": " + std::to_string(known.Frames[i].size()) + " functions, expected " + std::to_string(all.Frames[i].size()));
		}

		Expect(known.Functions.size() == all.Functions.size(), name + ": functions in the profiler: " + std::to_string(known.Functions.size()) + ", expected " + std::to_string(all.Functions.size()));
		for(size_t i = 0; i < std::min(known.Functions.size(), all.Functions.size()); i++) {
			ProfiledFunction& a = known.Functions[i];
			ProfiledFunction& b = all.Functions[i];
			bool ok = a.Address.Address == b.Address.Address && a.Address.Type == b.Address.Type && a.CallCount == b.CallCount && a.ExclusiveCycles == b.ExclusiveCycles && a.InclusiveCycles == b.InclusiveCycles && a.MinCycles == b.MinCycles && a.MaxCycles == b.MaxCycles;
			Expect(ok, name + ": function " + HexUtilities::ToHex32(b.Address.Address) + " in the profiler: " + std::to_string(a.CallCount) + " calls, " + std::to_string(a.ExclusiveCycles) + " clocks, expected " + std::to_string(b.CallCount) + ", " + std::to_string(b.ExclusiveCycles));
		}

		uint64_t executions = 0;
		for(int i = 0; i < 2; i++) {
			for(size_t j = 0; j < all.Counters[i].size(); j++) {
				AddressCounters& a = known.Counters[i][j];
				AddressCounters& b = all.Counters[i][j];
				executions += b.ExecCounter;
				Expect(a.ExecCounter == b.ExecCounter && a.ReadCounter == b.ReadCounter && a.WriteCounter == b.WriteCounter, name + ": accesses at " + HexUtilities::ToHex32((uint32_t)j) + ": " + std::to_string(a.ExecCounter) + " times run, expected " + std::to_string(b.ExecCounter));
				//The time of the last one is only known for each frame
				Expect((a.ExecStamp > 0) == (b.ExecStamp > 0) && a.ExecStamp <= known.Clock && (a.ExecStamp >= b.ExecStamp || b.ExecStamp - a.ExecStamp < 700000), name + ": time of the last execution at " + HexUtilities::ToHex32((uint32_t)j));
			}
		}
		Expect(executions > 1000000, name + ": " + std::to_string(executions / 4) + " instructions");
		return _errors == 0;
	}
};

//The addresses that the debugger shows for each instruction must be the ones that the instruction uses
class EffectiveAddressChecker final : public IPsxCoreHost
{
private:
	unique_ptr<PsxCore> _core;
	uint32_t _pc = 0;
	uint32_t _opCode = 0;
	EffectiveAddressInfo _expected; //of the last instruction
	uint32_t _accesses = 0;
	bool _isStarted = false;

	int _jumpDelay = 0;
	bool _isJumpTaken = false;
	uint32_t _jumpTarget = 0;
	uint32_t _jumpOpCode = 0;

	std::map<uint32_t, uint32_t> _checked; //by type of instruction
	int _errors = 0;

	void Error(string message)
	{
		if(++_errors <= 10) {
			std::cout << "  " << HexUtilities::ToHex32(_pc) << " " << PsxDisUtils::Disassemble(_pc, _opCode) << ": " << message << ", shown: " << HexUtilities::ToHex32((uint32_t)_expected.Address) << ", " << (int)_expected.ValueSize << " bytes\n";
		}
	}

	static uint32_t GetInstructionType(uint32_t opCode)
	{
		uint32_t type = opCode >> 26;
		if(type == 0) {
			return 0x100 | (opCode & 0x3F);
		} else if(type == 1) {
			return 0x200 | (opCode & 0x00010000 ? 1 : 0);
		}
		return type;
	}

	void ProcessAccess(uint32_t addr, uint8_t size, bool isDma)
	{
		if(isDma || !_isStarted) {
			return;
		}
		_accesses++;
		uint32_t type = _opCode >> 26;
		bool isPartial = type == 0x22 || type == 0x26 || type == 0x2A || type == 0x2E; //LWL, LWR, SWL, SWR
		uint32_t position = DebugUtilities::GetPsxPosition(addr);
		if(_expected.Address < 0) {
			if(position < DebugUtilities::PsxMemorySize) {
				Error("uses address " + HexUtilities::ToHex32(addr));
			}
		} else if(isPartial ? (position & ~3) != _expected.Address : position != _expected.Address || (_expected.ValueSize != size && _expected.ValueSize != 0)) {
			Error("uses address " + HexUtilities::ToHex32(addr) + ", " + std::to_string(size) + " bytes");
		} else {
			_checked[GetInstructionType(_opCode)]++;
		}
	}

	//Target of a jump, from the text that the debugger shows
	static bool GetTarget(uint32_t pc, uint32_t opCode, const PsxRegisters& regs, uint32_t& target, bool& isTaken)
	{
		uint32_t rs = regs.R[(opCode >> 21) & 0x1F];
		uint32_t rt = regs.R[(opCode >> 16) & 0x1F];
		isTaken = true;
		switch(opCode >> 26) {
			case 0x00:
				target = rs;
				return (opCode & 0x3E) == 0x08; //JR, JALR
			case 0x01: isTaken = opCode & 0x00010000 ? (int32_t)rs >= 0 : (int32_t)rs < 0; break;
			case 0x02:
			case 0x03: break;
			case 0x04: isTaken = rs == rt; break;
			case 0x05: isTaken = rs != rt; break;
			case 0x06: isTaken = (int32_t)rs <= 0; break;
			case 0x07: isTaken = (int32_t)rs > 0; break;
			default: return false;
		}
		string text = PsxDisUtils::Disassemble(pc, opCode);
		target = (uint32_t)HexUtilities::FromHex(text.substr(text.rfind('$') + 1));
		return true;
	}

public:
	void ProcessMemoryMoved() override {}
	void ProcessLogMessage(bool isError, const char* message) override {}
	void ProcessRead(uint32_t addr, uint32_t& value, uint8_t size, bool isDma) override { ProcessAccess(addr, size, isDma); }
	void ProcessWrite(uint32_t addr, uint32_t& value, uint8_t size, bool isDma) override { ProcessAccess(addr, size, isDma); }
	void ProcessInterrupt(uint32_t returnAddress, uint32_t address) override { _jumpDelay = 0; }

	void ProcessInstructionCount(uint32_t pc, uint32_t count) override {}

	uint8_t ProcessInstruction(uint32_t pc, uint32_t opCode) override
	{
		if(_isStarted && _expected.ValueSize > 0 && _accesses == 0) {
			Error("no memory access");
		}
		if(_jumpDelay > 0 && --_jumpDelay == 0) {
			if((_jumpTarget & 0x1FFFFFFF) != pc && (_jumpTarget & 0x1FFFFFFF) < 0x1FC80000) {
				Error("jumps to " + HexUtilities::ToHex32(_jumpTarget) + ", now at " + HexUtilities::ToHex32(pc));
			} else {
				_checked[GetInstructionType(_jumpOpCode)]++;
			}
		}

		_isStarted = true;
		_accesses = 0;
		_pc = pc;
		_opCode = opCode;

		PsxRegisters regs = _core->GetRegisters(false);
		PsxCpuState state = {};
		memcpy(state.R, regs.R, sizeof(state.R));
		state.SR = regs.SR;
		_expected = PsxDisUtils::GetEffectiveAddress(opCode, state);

		uint32_t target;
		bool isTaken;
		if(GetTarget(regs.PC, opCode, regs, target, isTaken)) {
			_jumpTarget = isTaken ? target : regs.PC + 8;
			_jumpOpCode = opCode;
			_jumpDelay = 2;
		}

		if(PsxDisUtils::IsReturnInstruction(opCode) || PsxDisUtils::IsUnconditionalJump(opCode) || PsxDisUtils::IsJumpToSub(opCode) || PsxDisUtils::IsConditionalJump(opCode)) {
			if(_jumpDelay != 2) {
				Error("isn't a jump");
			}
		} else if(_jumpDelay == 2) {
			Error("is a jump");
		}
		if(!PsxDisUtils::IsValid(opCode)) {
			Error("unknown instruction");
		}
		return PsxInstructionNeeds::SeeAgain | PsxInstructionNeeds::SeeNext;
	}

	bool HasError() { return _errors > 0; }

	//All the instructions that use an address
	string GetMissingInstructions()
	{
		static constexpr uint32_t opCodes[] = {
			0x00000008, 0x00000009, 0x04000000, 0x04010000, 0x08000000, 0x0C000000, 0x10010000, 0x14000000, 0x18000000, 0x1C000000, 0x80000000, 0x84000000, 0x88000000, 0x8C000000, 0x90000000, 0x94000000, 0x98000000, 0xA0000000, 0xA4000000, 0xA8000000, 0xAC000000, 0xB8000000, 0xC8000000, 0xE8000000
		};
		string missing;
		for(uint32_t opCode : opCodes) {
			if(_checked.find(GetInstructionType(opCode)) == _checked.end()) {
				missing += "  " + PsxDisUtils::Disassemble(0, opCode) + "\n";
			}
		}
		return missing;
	}

	bool Run(fs::path program, uint32_t frameCount)
	{
		PsxSettings settings;
		settings.DiscPath = program.string();
		_core = PsxCore::Create(this, settings);
		if(!_core) {
			return false;
		}
		_isStarted = false;
		_jumpDelay = 0;
		_expected = {};
		_core->SetHooks(true, true);
		PsxInput input;
		PsxFrame frame;
		for(uint32_t i = 0; i < frameCount; i++) {
			_core->RunFrame(input, frame);
		}
		_core.reset();
		return true;
	}
};
