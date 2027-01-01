//Uses the debugger like the application's windows do, while debug.z64 (tests/N64/src/debug.s) runs in its own thread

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
#include "N64/Debugger/N64DisUtils.h"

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
		LikelyCall,
		AfterLikelyCall,
		CallPointer,
		AfterCallPointer,
		CallMapped,
		AfterCallMapped,
		StoreMapped,
		LoadMapped,
		StoreByte,
		StoreHalf,
		StoreDouble,
		StoreLeft,
		StoreRight,
		LoadLeft,
		LoadRight,
		LoadDouble,
		StoreFraction,
		LoadFraction,
		StoreDoubleFraction,
		StoreUncached,
		StartCopy,
		StoreRsp,
		StartRsp,
		Function,
		CallSub,
		AfterCallSub,
		SubFunction,
		StackFunction,
		RecursiveFunction,
		CallSelf,
		AfterCallSelf,
		PointerFunction,
		MappedFunction,
		CallInMapped,
		AfterCallInMapped,
		MappedSubFunction,
		HandleException,
		HandleTrap,
		HandleInterrupt,
		HandleVblank,
		HandleTimer,
		EndHandler,
		HandleMemory,
		EndHandleMemory,
		CallPageFunction,
		AfterCallPageFunction,
		PageFunction,
		CallPageSub,
		AfterCallPageSub,

		//In the RSP's memory
		RspLoop,
		RspCall,
		RspAfterCall,
		RspStore,
		RspPair,
		RspStoreVector,
		RspCopy,
		RspEnd,
		RspFunction
	};

	static constexpr CpuType Main = CpuType::N64;
	static constexpr CpuType Rsp = CpuType::N64Rsp;
	static constexpr MemoryType Map = MemoryType::N64Memory;
	static constexpr MemoryType RspMap = MemoryType::N64RspMemory;

	//Data of the program in the work RAM
	static constexpr uint32_t Counter = 0x310000;
	static constexpr uint32_t TimerPeriod = 0x310030;
	static constexpr uint32_t CopyTarget = 0x312000;
	static constexpr uint32_t RspCopyTarget = 0x313000;

	static constexpr uint32_t Vector = 0x180; //The processor continues here after an exception
	static constexpr uint32_t RspPosition = DebugUtilities::N64RspPosition;
	static constexpr uint32_t RegisterPosition = DebugUtilities::N64RegisterPosition;
	static constexpr uint32_t ClocksPerLine = 11917;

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

	uint32_t ReadRam(uint32_t offset) { return _test.Read32(MemoryType::N64WorkRam, offset); }
	void WriteRam(uint32_t offset, uint32_t value)
	{
		for(int i = 0; i < 4; i++) {
			_debugger->GetMemoryDumper()->SetMemoryValue(MemoryType::N64WorkRam, offset + i, (uint8_t)(value >> (24 - i * 8)));
		}
	}

	uint32_t Get(Label label)
	{
		uint32_t value = _test.GetResult(32 + label) & 0x7FFFFF;
		return label >= RspLoop ? 0x1000 + value : value;
	}

	uint32_t GetPc(CpuType cpuType = Main) { return _debugger->GetProgramCounter(cpuType, true); }
	N64CpuState GetState() { return _test.Console->GetCpuState(); }
	N64RspState GetRspState() { return _test.Console->GetRspState(); }
	uint32_t GetRegister(string name)
	{
		for(int i = 0; i < 32; i++) {
			if(name == N64DisUtils::GetRegisterName(i)) {
				return (uint32_t)GetState().R[i];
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

	void ExpectPc(uint32_t pc, string message, CpuType cpuType = Main)
	{
		uint32_t actual = GetPc(cpuType);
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

	void Step(int32_t count, StepType type, BreakSource source = BreakSource::Unspecified, CpuType cpuType = Main)
	{
		_debugger->Step(cpuType, count, type, source);
		WaitForBreak();
	}
	void StepRsp(int32_t count, StepType type) { Step(count, type, BreakSource::Unspecified, Rsp); }

	static Breakpoint CreateBreakpoint(BreakpointTypeFlags type, MemoryType memType, uint32_t start, uint32_t end, string condition = "", CpuType cpuType = Main)
	{
		static uint32_t id = 0;
		Breakpoint bp;
		memset((void*)&bp, 0, sizeof(bp));
		bp._id = id++;
		bp._cpuType = cpuType;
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

	void RunRspTo(uint32_t addr)
	{
		RunTo(CreateBreakpoint(BreakpointTypeFlags::Execute, RspMap, addr, addr, "", Rsp));
		ExpectPc(addr, "breakpoint of the RSP", Rsp);
	}

	vector<StackFrameInfo> GetCallstack(CpuType cpuType = Main)
	{
		vector<StackFrameInfo> frames(512);
		uint32_t size = 0;
		_debugger->GetCallstackManager(cpuType)->GetCallstack(frames.data(), size);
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
		Expect(GetRegister("A0") == 5 && (GetRegister("RA") & 0x1FFFFFFF) == Get(AfterCallFunction), "registers in the function");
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
		//BLTZALL that doesn't jump: the next instruction isn't run
		RunTo(Get(LikelyCall));
		Step(1, StepType::Step);
		ExpectPc(Get(AfterLikelyCall), "after a likely call that isn't made");
		Expect(GetRegister("S5") == 0 && GetCallstack().size() == count - 2, "call stack after a likely call that isn't made");
		Step(3, StepType::Step);
		Expect(GetCallstack().size() == count - 2, "call stack after the next instructions");
		RunTo(Get(LikelyCall));
		loop = GetRegister("S0");
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterLikelyCall), "step over a likely call that isn't made");
		Expect(GetRegister("S0") == loop, "step over a likely call that isn't made: other loop");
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
		for(int i = 0; i < 5 && GetPc() != Vector; i++) {
			//(Also stops at the other exceptions: virtual memory)
			_debugger->Step(Main, 1, StepType::RunToIrq);
			WaitForBreak();
		}
		ExpectPc(Vector, "run to the interrupt");
		Done("exceptions and interrupts");
	}

	//A function in the virtual memory: nothing is there at first, the processor has to run the handler that adds it
	void CheckVirtualMemory()
	{
		RunTo(Get(CallMapped));
		const size_t count = GetCallstack().size();
		const uint32_t loop = GetRegister("S0");
		Step(1, StepType::StepOver);
		ExpectPc(Get(AfterCallMapped), "step over the call");
		Expect(GetRegister("S0") == loop && GetRegister("V0") == 0x4322, "result of the function: " + HexUtilities::ToHex32(GetRegister("V0")));
		Expect(GetCallstack().size() == count, "call stack after the call: " + std::to_string(GetCallstack().size()) + ", before " + std::to_string(count));

		RunTo(Get(CallMapped));
		Step(2, StepType::Step);
		ExpectPc(0, "step into the function: the handler comes first");
		vector<StackFrameInfo> frames = GetCallstack();
		Expect(frames.size() == count + 2 && frames.back().Flags == StackFrameFlags::Irq && frames.back().Target == 0, "call stack in the handler: " + std::to_string(frames.size()));
		RunTo(Get(EndHandleMemory));
		Step(1, StepType::Step);
		ExpectPc(Get(MappedFunction), "after the handler");
		frames = GetCallstack();
		Expect(frames.size() == count + 1 && IsFrame(frames.back(), Get(CallMapped), Get(MappedFunction), Get(AfterCallMapped)), "call stack in the function: " + std::to_string(frames.size()));
		Expect((uint32_t)GetState().PC == (0x10000000 | (Get(MappedFunction) & 0xFFF)), "program counter: " + HexUtilities::ToHex32((uint32_t)GetState().PC));

		Step(2, StepType::Step);
		ExpectPc(Get(CallInMapped), "steps in the function");
		Step(2, StepType::Step);
		ExpectPc(Get(MappedSubFunction), "step into a call");
		frames = GetCallstack();
		Expect(frames.size() == count + 2 && IsFrame(frames.back(), Get(CallInMapped), Get(MappedSubFunction), Get(AfterCallInMapped)), "call stack in the second function");
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallInMapped), "step out");
		Step(1, StepType::StepOut);
		ExpectPc(Get(AfterCallMapped), "step out twice");
		Expect(GetCallstack().size() == count, "call stack at the end");

		//The next instruction is changed: the program goes on in the virtual memory
		RunTo(Get(CallInMapped));
		_debugger->SetProgramCounter(Main, Get(MappedFunction));
		Expect((uint32_t)GetState().PC == (0x10000000 | (Get(MappedFunction) & 0xFFF)), "next instruction in the virtual memory: " + HexUtilities::ToHex32((uint32_t)GetState().PC));
		N64CpuState state = GetState();
		state.R[29] += 8;
		_debugger->SetCpuState(state, Main);
		RunTo(Get(AfterCallMapped));
		Expect(GetRegister("V0") == 0x4322 && GetCallstack().size() <= count + 1, "result after the change");
		Done("virtual memory");
	}

	void CheckInterruptedCalls()
	{
		//Find interrupts between a call and its delay slot (the call is made again after them), between the delay slot and the function, and
		//at the end of the function. (The first ones are only possible if the call is the last instruction of 4 KB, see N64DebugRun.cpp)
		Expect((Get(CallPageSub) & 0xFFF) == 0xFFC, "place of the call: " + HexUtilities::ToHex32(Get(CallPageSub)));
		RunTo(Get(Loop));
		size_t count = GetCallstack().size();
		uint32_t period = 3511;
		WriteRam(TimerPeriod, period);
		std::map<uint32_t, bool> found = { { Get(CallPageSub), false }, { Get(SubFunction), false }, { Get(AfterCallSub), false }, { Get(AfterCallTrap), false } };
		int interrupts = 0;
		SetBreakpoints({ CreateBreakpoint(BreakpointTypeFlags::Execute, Map, Get(HandleTimer), Get(HandleTimer)) });
		auto isFound = [&](std::pair<uint32_t, bool> item) { return item.second; };
		for(; interrupts < 20000 && !std::all_of(found.begin(), found.end(), isFound); interrupts++) {
			_debugger->Run();
			if(!WaitForBreak()) {
				break;
			}
			if(interrupts % 8 == 7) {
				//(The program does the same again and again: other times are needed to see other places)
				period = 3511 + (period - 3511 + 37) % 1009;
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
			} else if(returnAddress == Get(CallPageSub)) {
				Expect(frames.size() >= 2 && IsFrame(frames[frames.size() - 2], Get(CallPageFunction), Get(PageFunction), Get(AfterCallPageFunction)), name + ": function before the interrupt");
			} else if(returnAddress == Get(AfterCallSub)) {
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
		std::cout << "     " << interrupts << " interrupts\n";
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
		uint32_t stack = GetRegister("SP") & 0x7FFFFF;
		vector<Case> cases = {
			{ "write in the work RAM", write, Map, Counter, Get(StoreCounter), MemoryOperationType::Write, Counter },
			{ "read in the work RAM, last byte of a value", read, Map, Counter + 3, Get(LoadCounter), MemoryOperationType::Read, Counter },
			{ "write in the work RAM (memory type)", write, MemoryType::N64WorkRam, Counter, Get(StoreCounter), MemoryOperationType::Write, Counter },
			{ "argument on the stack, in a delay slot", write, Map, stack + 16, Get(CallStack) + 4, MemoryOperationType::Write, stack + 16 },
			{ "SB", write, Map, Counter + 0x41, Get(StoreByte), MemoryOperationType::Write, Counter + 0x41 },
			{ "SH, second byte", write, Map, Counter + 0x47, Get(StoreHalf), MemoryOperationType::Write, Counter + 0x46 },
			{ "SD, first half", write, Map, Counter + 0x4A, Get(StoreDouble), MemoryOperationType::Write, Counter + 0x48 },
			{ "SD, second half", write, Map, Counter + 0x4D, Get(StoreDouble), MemoryOperationType::Write, Counter + 0x4C },
			{ "LD, second half", read, Map, Counter + 0x4C, Get(LoadDouble), MemoryOperationType::Read, Counter + 0x4C },
			{ "SWL, last byte of 3", write, Map, Counter + 0x53, Get(StoreLeft), MemoryOperationType::Write, 0 },
			{ "SWR, first byte of 3", write, Map, Counter + 0x54, Get(StoreRight), MemoryOperationType::Write, 0 },
			{ "LWL", read, Map, Counter + 0x52, Get(LoadLeft), MemoryOperationType::Read, 0 },
			{ "SWC1", write, Map, Counter + 0x58, Get(StoreFraction), MemoryOperationType::Write, Counter + 0x58 },
			{ "LWC1", read, Map, Counter + 0x58, Get(LoadFraction), MemoryOperationType::Read, Counter + 0x58 },
			{ "SDC1", write, Map, Counter + 0x67, Get(StoreDoubleFraction), MemoryOperationType::Write, Counter + 0x64 },
			{ "without the cache", write, Map, Counter + 0x70, Get(StoreUncached), MemoryOperationType::Write, Counter + 0x70 },
			{ "virtual memory: write", write, Map, Counter + 0x80, Get(StoreMapped), MemoryOperationType::Write, Counter + 0x80 },
			{ "virtual memory: read", read, MemoryType::N64WorkRam, Counter + 0x80, Get(LoadMapped), MemoryOperationType::Read, Counter + 0x80 },
			{ "memory of the RSP", write, Map, RspPosition + 0x10, Get(StoreRsp), MemoryOperationType::Write, RspPosition + 0x10 },
			{ "register of the RSP", write, Map, RegisterPosition + 0x10, Get(StartRsp), MemoryOperationType::Write, RegisterPosition + 0x10 },
			{ "register of the copies", write, Map, RegisterPosition + 0x70C, Get(StartCopy), MemoryOperationType::Write, RegisterPosition + 0x70C },
			{ "register of the picture", write, Map, RegisterPosition + 0x510, Get(HandleVblank), MemoryOperationType::Write, RegisterPosition + 0x510 },
			{ "write of a copy", write, Map, CopyTarget + 8, 0, MemoryOperationType::DmaWrite, CopyTarget + 8 },
			{ "write of a copy (memory type)", write, MemoryType::N64WorkRam, CopyTarget, 0, MemoryOperationType::DmaWrite, CopyTarget },
			{ "read of a copy, in the cartridge", read, MemoryType::N64PrgRom, 0x1004, 0, MemoryOperationType::DmaRead, DebugUtilities::N64RomPosition + 0x1004 },
			{ "write of a copy of the RSP", write, Map, RspCopyTarget + 0x1C, 0, MemoryOperationType::DmaWrite, RspCopyTarget + 0x1C },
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
			//(0: a part of a value, the engine can show it in several ways)
			Expect(test.OperationAddress == 0 || operation.Address == test.OperationAddress, string(test.Name) + ": address " + HexUtilities::ToHex32(operation.Address));
		}

		//The debugger doesn't see the instructions that it already knows (see N64InstructionNeeds), except when something has changed while it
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
		RunTo(CreateBreakpoint(BreakpointTypeFlags::Execute, Map, Get(SubFunction), Get(SubFunction), "[$" + HexUtilities::ToHex32(0x80000003 + Counter) + "] == " + std::to_string(value & 0xFF) + " && ra == $" + HexUtilities::ToHex32(0x80000000 + Get(AfterCallSub))));
		Expect((GetRegister("S0") & 0xFF) == (value & 0xFF), "value in the memory");
		//The user types the addresses of the game, which are the ones that the application shows
		value += 3;
		string game = HexUtilities::ToHex32(0x80000000 + Counter);
		RunTo(CreateBreakpoint(write, Map, Counter, Counter + 3, "address == $" + game + " && value == " + std::to_string(value) + " && pc == $" + HexUtilities::ToHex32(0x80000000 + Get(StoreCounter)) + " && {$" + game + "} == {s1}"));
		ExpectPc(Get(StoreCounter), "address of the game");
		Expect(GetRegister("S0") == value, "address of the game: value");

		EvalResultType type;
		int64_t counter = ReadRam(Counter);
		auto evaluate = [&](string expression) { return _debugger->EvaluateExpression(expression, Main, type, false); };
		//The first byte is the upper one on this console
		Expect(evaluate("[$" + game + " + 3]") == (counter & 0xFF) && type == EvalResultType::Numeric, "[address]");
		Expect(evaluate("{$" + game + " + 2}") == (counter & 0xFFFF), "{address}");
		Expect(evaluate("({$" + game + "} << 16) | {$" + game + " + 2}") == counter, "32 bits");
		Expect(evaluate("{s1 + $20000002}") == (counter & 0xFFFF), "{register}, address without the cache");
		Expect(evaluate("{$" + HexUtilities::ToHex(Counter + 2) + "}") == (counter & 0xFFFF), "{address without its first digit}");
		Expect(evaluate(":$" + game) == Counter, ":address");
		Expect(evaluate("oppc") == 0x80000000 + (int64_t)Get(StoreCounter), "oppc: " + HexUtilities::ToHex((uint64_t)evaluate("oppc")));
		Expect(evaluate("[$82000000]") == 0 && evaluate("[$FFFE0130]") == 0, "addresses without a memory");
		N64CpuState state = GetState();
		Expect(evaluate("f4") == (uint32_t)state.F[4] && evaluate("sr") == (uint32_t)state.Cop0[12] && evaluate("hi") == (uint32_t)state.HI && evaluate("compare") == (uint32_t)state.Cop0[11] && evaluate("sr") == 0x34000401, "coprocessors");

		//Labels are the addresses that games use, too
		_debugger->GetLabelManager()->SetLabel(Counter, MemoryType::N64WorkRam, "MyCounter", "");
		Expect(evaluate("s1 == MyCounter") == 1 && evaluate("{MyCounter + 2}") == (counter & 0xFFFF), "label");
		RunTo(CreateBreakpoint(write, Map, 0, RspPosition - 1, "address == MyCounter"));
		ExpectPc(Get(StoreCounter), "label in a condition");
		_debugger->GetLabelManager()->SetLabel(Counter, MemoryType::N64WorkRam, "", "");
		Done("breakpoints with a condition");
	}

	struct Position
	{
		N64CpuState Cpu;
		N64RspState Rsp;
		uint32_t Scanline;
		uint32_t Cycle;

		bool operator==(const Position& other) const { return GetDifferences(*this, other).empty(); }
	};

	Position GetPosition()
	{
		N64State state = _test.Console->GetState();
		return { state.Cpu, state.Rsp, state.Ppu.Scanline, state.Ppu.Cycle };
	}

	static string GetDifferences(const Position& actual, const Position& expected)
	{
		string text;
		auto add = [&](string name, uint64_t a, uint64_t b) {
			if(a != b) {
				text += (text.empty() ? "" : ", ") + name + " " + HexUtilities::ToHex(a) + " (expected " + HexUtilities::ToHex(b) + ")";
			}
		};
		add("PC", actual.Cpu.PC, expected.Cpu.PC);
		add("clock", actual.Cpu.CycleCount, expected.Cpu.CycleCount);
		add("HI", actual.Cpu.HI, expected.Cpu.HI);
		add("LO", actual.Cpu.LO, expected.Cpu.LO);
		add("delay slot", actual.Cpu.IsDelaySlot, expected.Cpu.IsDelaySlot);
		for(int i = 0; i < 32; i++) {
			add(N64DisUtils::GetRegisterName(i), actual.Cpu.R[i], expected.Cpu.R[i]);
			add("F" + std::to_string(i), actual.Cpu.F[i], expected.Cpu.F[i]);
			if(i != 1) {
				//(Not the random number)
				add(N64DisUtils::GetCop0Name(i, Main), actual.Cpu.Cop0[i], expected.Cpu.Cop0[i]);
			}
			add(string("RSP ") + N64DisUtils::GetRegisterName(i), actual.Rsp.R[i], expected.Rsp.R[i]);
			for(int n = 0; n < 8; n++) {
				add("RSP V" + std::to_string(i) + "[" + std::to_string(n) + "]", actual.Rsp.V[i][n], expected.Rsp.V[i][n]);
			}
		}
		add("RSP PC", actual.Rsp.PC, expected.Rsp.PC);
		add("RSP status", actual.Rsp.Status, expected.Rsp.Status);
		add("line", actual.Scanline, expected.Scanline);
		add("clock in the line", actual.Cycle, expected.Cycle);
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
		uint64_t clocks = end.Cpu.CycleCount - start.Cpu.CycleCount;
		Expect(clocks >= ClocksPerLine && clocks < ClocksPerLine + 400, "one line: " + std::to_string(clocks) + " clocks");
		Expect(end.Scanline == (start.Scanline + 1) % 263 && std::abs((int)end.Cycle - (int)start.Cycle) < 1000, "line " + std::to_string(end.Scanline) + ", " + std::to_string(end.Cycle) + " after line " + std::to_string(start.Scanline) + ", " + std::to_string(start.Cycle));
		start = end;
		Step(600, StepType::PpuStep, BreakSource::PpuStep);
		clocks = GetPosition().Cpu.CycleCount - start.Cpu.CycleCount;
		Expect(clocks >= 600 && clocks < 1000, "600 clocks: " + std::to_string(clocks));
		for(int target : { 100, 100, 224, 0 }) {
			Step(target, StepType::SpecificScanline, BreakSource::PpuStep);
			Position position = GetPosition();
			Expect(position.Scanline == (uint32_t)target && position.Cycle < 1500, "line " + std::to_string(target) + ": " + std::to_string(position.Scanline) + ", " + std::to_string(position.Cycle));
		}

		_debugger->PauseOnNextFrame();
		WaitForBreak();
		frame = _test.Emu.GetFrameCount();
		_debugger->PauseOnNextFrame();
		WaitForBreak();
		Expect(_test.Emu.GetFrameCount() == frame + 1, "run a single frame");
		Done("frame and line steps");
	}

	//Registers for fractions: when there are 16 of them (FR is 0), the odd ones are the upper halves of the even ones
	void CheckFloatRegisters()
	{
		constexpr uint32_t code = 0x380000; //Not used by the program
		constexpr uint32_t moveToF5 = 0x44842800; //mtc1 a0,f5
		for(int i = 0; i < 4; i++) {
			_debugger->GetMemoryDumper()->SetMemoryValue(MemoryType::N64WorkRam, code + i, (uint8_t)(moveToF5 >> (24 - i * 8)));
		}

		const N64CpuState start = GetState();
		N64CpuState state = start;
		state.Cop0[12] &= ~0x04000000ull;
		_debugger->SetCpuState(state, Main);
		state = GetState();
		state.F[4] = 0x1111111122222222;
		_debugger->SetCpuState(state, Main);
		state = GetState();
		Expect(state.F[4] == 0x1111111122222222 && state.F[5] == 0x11111111, "FR 0: upper half of F4");
		state.F[5] = 0x33333333;
		_debugger->SetCpuState(state, Main);
		Expect(GetState().F[4] == 0x3333333322222222, "FR 0: F5");

		_debugger->SetProgramCounter(Main, code);
		Step(1, StepType::Step);
		const uint64_t value = (uint32_t)state.R[4];
		Expect(GetState().F[5] == value && GetState().F[4] == (value << 32 | 0x22222222), "FR 0: instruction that changes F5");

		state = GetState();
		state.Cop0[12] = start.Cop0[12];
		_debugger->SetCpuState(state, Main);
		state = start;
		state.Cop0[9] = GetState().Cop0[9];
		_debugger->SetCpuState(state, Main);
		Expect(GetState().PC == start.PC && GetState().F[4] == start.F[4] && GetState().F[5] == start.F[5], "registers after the test for FR 0");
	}

	void CheckChanges()
	{
		//Registers
		RunTo(Get(Function));
		N64CpuState state = GetState();
		state.R[4] = 1000;
		state.LO = 0x123456789ABCDEF0;
		state.F[20] = 0x400921FB54442D18;
		state.Cop0[18] = 0x00310000;
		_debugger->SetCpuState(state, Main);
		N64CpuState newState = GetState();
		Expect(newState.R[4] == 1000 && newState.LO == 0x123456789ABCDEF0 && newState.F[20] == 0x400921FB54442D18 && newState.Cop0[18] == 0x00310000 && GetPc() == Get(Function), "registers");
		state.Cop0[18] = 0;
		_debugger->SetCpuState(state, Main);
		RunTo(Get(AfterCallSub));
		Expect(GetRegister("V0") == 1011, "result with another value");
		CheckFloatRegisters();

		//Next instruction, also from a delay slot: the jump isn't made then
		RunTo(Get(Loop));
		_debugger->SetProgramCounter(Main, Get(CallSub));
		ExpectPc(Get(CallSub), "next instruction");
		Expect(GetState().PC == (0xFFFFFFFF80000000 | Get(CallSub)), "next instruction, address of the processor: " + HexUtilities::ToHex(GetState().PC));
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
				_debugger->GetMemoryDumper()->SetMemoryValue(value == 0x20 ? MemoryType::N64WorkRam : Map, addr + 3, value);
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

	//Like the application: the console stops between 2 instructions of the main processor first
	void SaveState(stringstream& saved)
	{
		{
			auto lock = _test.Emu.AcquireLock();
			_test.Emu.GetSaveStateManager()->SaveState(saved);
		}
		WaitForBreak();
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
		for(uint32_t address : { Get(CallSub), Get(CallSub) + 4, Get(SubFunction), Get(AfterCallSub) + 4, Get(HandleVblank), Get(CallTrap), Get(StoreFraction), Get(StartCopy) + 4, Get(StartRsp) + 8, Get(MappedFunction) }) {
			RunTo(address);
			stringstream saved;
			SaveState(saved);
			Position start = GetPosition();
			Expect(GetPc() == address, "position after saving the state");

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
		SaveState(saved);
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
			if(i == 1) {
				//(Without the window, the engine uses its recompiler, which doesn't have exactly the same speed)
				ExpectPosition(GetPosition(), end, "position after 2 frames");
				Expect(GetRamChecksum(_test) == memory, "memory after 2 frames");
			} else {
				Expect(ReadRam(Counter) > start.Cpu.R[16] + 100, "the game goes on");
			}
		}

		//The window is opened while the game is stopped at the end of a frame: the next instruction is shown
		_test.OpenDebuggerWindow(false);
		Step(1, StepType::PpuFrame);
		for(uint32_t address = Get(Loop); address < Get(EndHandler) + 24; address += 4) {
			_debugger->GetDisassembler()->InvalidateCache({ (int32_t)address, MemoryType::N64WorkRam }, Main);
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
		for(uint32_t address : { Get(CallFunction), Get(CallTrap), Get(StartCopy), Get(CallMapped), Get(StartRsp) }) {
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
			//(The access isn't at the start of the instruction)
			ExpectPc(Get(StoreCounter), "step after the step back");
			Expect(GetRegister("S0") == loop && GetPosition().Cpu.CycleCount <= access.Cpu.CycleCount && GetPosition().Cpu.CycleCount + 50 > access.Cpu.CycleCount, "position of an access");
		}

		frame = _test.Emu.GetFrameCount();
		RunTo(Get(Loop));
		Step((int)StepBackType::Frame, StepType::StepBack);
		uint32_t newFrame = _test.Emu.GetFrameCount();
		Expect(newFrame + 2 >= frame && newFrame <= frame, "one frame back");

		//Without the debugger's window (e.g. from the trace logger, while nothing is logged)
		_test.OpenDebuggerWindow(false);
		Step(2, StepType::PpuFrame);
		uint64_t clock = GetPosition().Cpu.CycleCount;
		Step((int)StepBackType::Instruction, StepType::StepBack);
		uint64_t newClock = GetPosition().Cpu.CycleCount;
		Expect(newClock < clock && newClock > clock - ClocksPerLine, "step back from the end of a frame: " + std::to_string(newClock) + ", before " + std::to_string(clock));
		_test.OpenDebuggerWindow(true);
		Step(1, StepType::PpuFrame);
		Done("step back");

		//The window was just opened: the last states come from the time when the recompilers ran the game
		for(int frames : { 1, 20, 29, 45 }) {
			for(bool isRspOpen : { false, true }) {
				_test.OpenDebuggerWindow(false);
				Step(frames, StepType::PpuFrame);
				_test.OpenDebuggerWindow(true, isRspOpen);
				RunTo(Get(CallFunction));
				vector<Position> positions;
				for(int i = 0; i < 4; i++) {
					positions.push_back(GetPosition());
					Step(1, StepType::Step);
				}
				for(int i = 3; i >= 0; i--) {
					Step((int)StepBackType::Instruction, StepType::StepBack);
					ExpectPosition(GetPosition(), positions[i], "step back to instruction " + std::to_string(i) + ", " + std::to_string(frames) + " frames after the window was closed");
				}
			}
		}
		_test.OpenDebuggerWindow(true);
		Step(1, StepType::PpuFrame);
		_test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 0;
		Done("step back just after the window was opened");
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
		string suffix = " | S0 " + number + " R17 80310000 LO " + HexUtilities::ToHex32((uint32_t)GetState().LO);
		RunTo(Get(CallFunction));
		vector<TraceRow> rows(20);
		uint32_t rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 20);
		options->Enabled = false;
		_debugger->GetTraceLogger(Main)->SetOptions(*options);

		//The last rows are returned first. The values are those of the memory when the rows are read.
		auto getPc = [&](uint32_t offset) { return HexUtilities::ToHex32(0x80000000 + Get(StoreCounter) + offset) + " "; };
		vector<string> expected = {
			getPc(0) + "SW S0, (S1) [$80310000] = $" + number + suffix,
			getPc(4) + "LW S2, (S1) [$80310000] = $" + number + suffix,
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
		_debugger->GetLabelManager()->SetLabel(Get(SubFunction), MemoryType::N64WorkRam, "MyFunction", "");
		expectLines(getLines(Get(CallSub)), { HexUtilities::ToHex32(Get(CallSub)) + " JAL MyFunction" });
		_debugger->GetLabelManager()->SetLabel(Get(SubFunction), MemoryType::N64WorkRam, "", "");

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
		_test.WriteRaw(MemoryType::N64WorkRam, offset + 3, 0x33);
		RunTo(Get(SubFunction) + 4);
		expectLines(getLines(offset), { HexUtilities::ToHex32(offset) + " ADDIU V0, V0, #$33" });
		_test.WriteRaw(MemoryType::N64WorkRam, offset + 3, 0x01);
		RunTo(Get(SubFunction) + 4);
		expectLines(getLines(offset), { HexUtilities::ToHex32(offset) + " ADDIU V0, V0, #$1" });
		Done("disassembly");

		//Profiler
		_debugger->GetCallstackManager(Main)->GetProfiler()->Reset();
		uint32_t loops = ReadRam(Counter);
		uint64_t clocks = GetPosition().Cpu.CycleCount;
		Step(3, StepType::PpuFrame);
		loops = ReadRam(Counter) - loops;
		clocks = GetPosition().Cpu.CycleCount - clocks;
		vector<ProfiledFunction> functions(100000);
		uint32_t functionCount = 0;
		_debugger->GetCallstackManager(Main)->GetProfiler()->GetProfilerData(functions.data(), functionCount);
		auto getCalls = [&](uint32_t address) -> uint64_t {
			for(uint32_t i = 0; i < functionCount; i++) {
				if(functions[i].Address.Address == (int32_t)address && functions[i].Address.Type == MemoryType::N64WorkRam) {
					return functions[i].CallCount;
				}
			}
			return 0;
		};
		auto near = [](uint64_t a, uint64_t b) { return a + 1 >= b && b + 1 >= a; };
		Expect(loops > 100 && near(getCalls(Get(Function)), loops) && near(getCalls(Get(SubFunction)), loops) && near(getCalls(Get(PointerFunction)), loops) && near(getCalls(Get(MappedFunction)), loops) && near(getCalls(Get(MappedSubFunction)), loops), "calls: " + std::to_string(getCalls(Get(Function))) + ", expected " + std::to_string(loops));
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
		Expect(mapSize == DebugUtilities::N64MemorySize, "size of the memory map");
		std::set<uint32_t> addresses = { 0, 4, mapSize / 2, mapSize - 0x20000, mapSize - 4, GetPc() };
		for(MemoryType type : { MemoryType::N64WorkRam, MemoryType::N64RspDmem, MemoryType::N64RspImem, MemoryType::N64PrgRom, MemoryType::N64PifRam }) {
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
		Expect(features.CpuVectorCount == 4, "places: " + std::to_string(features.CpuVectorCount));
		Expect(features.CpuVectors[0].Address == RspPosition + 0x40 && features.CpuVectors[1].Address == 0x400 && features.CpuVectors[2].Address == Vector && features.CpuVectors[3].Address == 0, "addresses of the places");
		Done("search in the disassembly");
	}

	void CheckScripts()
	{
		//The script's window doesn't open the debugger's one: the processor's instructions are only given to the script
		_test.OpenDebuggerWindow(false);
		string script = R"lua(
			local loops, writes, reads, copies, calls, results = 0, 0, 0, 0, 0, 0
			local map, rsp = emu.memType.n64Memory, emu.memType.n64RspMemory
			local label = function(i) return emu.read32(0x80300000 + (32 + i) * 4, map) end
			local call = label(CALL)
			local rspFunction = 0x1000 + label(FUNCTION)
			emu.addMemoryCallback(function() loops = loops + 1 end, emu.callbackType.exec, call, call, emu.cpuType.n64, map)
			emu.addMemoryCallback(function(address, value) writes = writes + 1 end, emu.callbackType.write, 0x310000, 0x310000, emu.cpuType.n64, emu.memType.n64WorkRam)
			emu.addMemoryCallback(function(address, value) reads = reads + 1 end, emu.callbackType.read, 0x80310000, 0x80310000, emu.cpuType.n64, map)
			emu.addMemoryCallback(function(address, value) copies = copies + 1 end, emu.callbackType.write, 0x80312004, 0x80312004, emu.cpuType.n64, map)
			emu.addMemoryCallback(function() calls = calls + 1 end, emu.callbackType.exec, rspFunction, rspFunction, emu.cpuType.n64Rsp, rsp)
			emu.addMemoryCallback(function(address, value) results = results + 1 end, emu.callbackType.write, 0x14, 0x14, emu.cpuType.n64Rsp, emu.memType.n64RspDmem)

			local frames, start = 0, 0
			local read = function(offset) return emu.read32(offset, emu.memType.n64WorkRam) end
			emu.addEventCallback(function()
				frames = frames + 1
				if frames == 2 then
					loops, writes, reads, copies, calls, results = 0, 0, 0, 0, 0, 0
					start = read(0x310000)
				elseif frames == 8 then
					local state = emu.getState()
					local near = function(a, b) return math.abs(a - b) <= 1 end
					local count = read(0x310000) - start
					local ok = count > 100 and near(loops, count) and near(writes, count) and near(reads, count) and near(copies, count) and near(calls, count) and near(results, count)
					ok = ok and emu.read32(0x80310000, map) == read(0x310000) and emu.read32(0xA4000010, map) == emu.read32(0x10, emu.memType.n64RspDmem)
					ok = ok and state["rsp.pc"] >= 0x1000 and state["rsp.r0"] == 0
					emu.log(string.format("RESULT %s %08X", tostring(ok), state["cpu.r17"] & 0xFFFFFFFF) .. string.format(" (%d %d %d %d %d %d %d)", count, loops, writes, reads, copies, calls, results))
				end
			end, emu.eventType.endFrame)
		)lua";
		script.replace(script.find("CALL"), 4, std::to_string((int)CallFunction));
		script.replace(script.find("FUNCTION"), 8, std::to_string((int)RspFunction));

		int id = _debugger->GetScriptManager()->LoadScript("test.lua", "", script, -1);
		string log;
		_debugger->Run();
		WaitFor([&]() {
			log = _debugger->GetScriptManager()->GetScriptLog(id);
			return log.find("RESULT") != string::npos || log.find("rror") != string::npos;
		});
		_debugger->GetScriptManager()->RemoveScript(id);
		Expect(log.find("RESULT true 80310000") != string::npos, "script: " + log);
		_test.OpenDebuggerWindow(true);
		Done("Lua script");
	}

	//---- The RSP's program: its window is open, too ----

	void CheckRsp()
	{
		_test.OpenDebuggerWindow(true, true);
		RunRspTo(Get(RspCall));
		uint32_t number = GetRspState().R[4];
		StepRsp(1, StepType::Step);
		ExpectPc(Get(RspCall) + 4, "delay slot of JAL", Rsp);
		StepRsp(1, StepType::Step);
		ExpectPc(Get(RspFunction), "step into JAL", Rsp);
		vector<StackFrameInfo> frames = GetCallstack(Rsp);
		const size_t count = frames.size();
		Expect(count > 0 && IsFrame(frames.back(), Get(RspCall), Get(RspFunction), Get(RspAfterCall)), "call stack in the function");
		StepRsp(1, StepType::StepOut);
		ExpectPc(Get(RspAfterCall), "step out", Rsp);
		Expect(GetRspState().R[2] == number + 6 && GetCallstack(Rsp).size() == count - 1, "result of the function");
		RunRspTo(Get(RspCall));
		StepRsp(1, StepType::StepOver);
		ExpectPc(Get(RspAfterCall), "step over JAL", Rsp);
		for(int i = 0; i < 30; i++) {
			uint32_t pc = GetPc(Rsp);
			StepRsp(1, StepType::Step);
			if(pc == Get(RspEnd)) {
				ExpectPc(0x1000, "start of the next program", Rsp);
				break;
			} else if(GetPc(Rsp) != pc + 4 && !(pc > Get(RspCopy) && pc < Get(RspEnd) && GetPc(Rsp) == Get(RspCopy) + 4)) {
				ExpectPc(pc + 4, "step", Rsp);
				break;
			}
			Expect(i < 29, "the program doesn't end");
		}
		Done("RSP: steps");

		//Two instructions that run at the same time are still shown one after the other
		for(int i = 0; i < 3; i++) {
			RunRspTo(Get(RspPair));
			N64RspState before = GetRspState();
			StepRsp(1, StepType::Step);
			ExpectPc(Get(RspPair) + 4, "second instruction", Rsp);
			N64RspState after = GetRspState();
			Expect(after.V[3][1] == before.V[1][1] * 2 && after.V[3][1] != 0 && after.R[7] == before.R[7], "result of the first instruction");
			StepRsp(1, StepType::Step);
			ExpectPc(Get(RspPair) + 8, "instruction after both", Rsp);
			Expect(GetRspState().R[7] == 0x30, "result of the second instruction");
			//A breakpoint at the second one
			RunRspTo(Get(RspPair) + 4);
		}
		Done("RSP: instructions that run at the same time");

		struct Case
		{
			const char* Name;
			BreakpointTypeFlags Type;
			MemoryType MemType;
			uint32_t Address;
			uint32_t Pc;
			MemoryOperationType Operation;
			uint32_t OperationAddress;
		};
		constexpr BreakpointTypeFlags read = BreakpointTypeFlags::Read;
		constexpr BreakpointTypeFlags write = BreakpointTypeFlags::Write;
		for(const Case& test : vector<Case> {
				 { "LW", read, RspMap, 0x10, 0x1000, MemoryOperationType::Read, 0x10 },
				 { "SW, last byte", write, RspMap, 0x17, Get(RspStore), MemoryOperationType::Write, 0x14 },
				 { "SW (memory type)", write, MemoryType::N64RspDmem, 0x14, Get(RspStore), MemoryOperationType::Write, 0x14 },
				 { "LQV", read, RspMap, 0x2F, Get(RspStore) + 4, MemoryOperationType::Read, 0x2C },
				 { "SQV", write, RspMap, 0x38, Get(RspStoreVector), MemoryOperationType::Write, 0x38 },
				 { "copy to the work RAM", read, RspMap, 0x3C, 0, MemoryOperationType::DmaRead, 0x3C },
			 }) {
			Breakpoint breakpoint = CreateBreakpoint(test.Type, test.MemType, test.Address, test.Address, "", Rsp);
			RunTo(breakpoint);
			if(test.Pc) {
				ExpectPc(test.Pc, test.Name, Rsp);
			}
			MemoryOperationInfo operation = _debugger->GetInstructionProgress(Rsp).LastMemOperation;
			Expect(operation.Type == test.Operation && operation.Address == test.OperationAddress, string(test.Name) + ": type of access " + std::to_string((int)operation.Type) + ", address " + HexUtilities::ToHex32(operation.Address));
		}
		//Both bytes of SSV, after the 16 bytes of SQV
		SetBreakpoints({ CreateBreakpoint(write, RspMap, 0x33, 0x33, "value < $10000", Rsp) });
		_debugger->Run();
		WaitForBreak();
		SetBreakpoints({});
		ExpectPc(Get(RspStoreVector) + 4, "SSV", Rsp);

		RunRspTo(Get(RspFunction));
		number = GetRspState().R[4] + 5;
		RunTo(CreateBreakpoint(BreakpointTypeFlags::Execute, RspMap, Get(RspFunction), Get(RspFunction), "a0 == " + std::to_string(number) + " && pc == $" + HexUtilities::ToHex((uint16_t)Get(RspFunction)) + " && {$12} == " + std::to_string((number - 1) & 0xFFFF), Rsp));
		Expect(GetRspState().R[4] == number, "value of a register");
		Done("RSP: breakpoints");

		//Registers, vectors, next instruction
		RunRspTo(Get(RspPair));
		N64RspState state = GetRspState();
		state.R[9] = 0x12345678;
		for(int i = 0; i < 8; i++) {
			state.V[1][i] = (uint16_t)(0x1000 + i);
		}
		state.VCC = 0xA55A;
		state.VCO = 0;
		_debugger->SetCpuState(state, Rsp);
		N64RspState newState = GetRspState();
		Expect(newState.R[9] == 0x12345678 && newState.VCC == 0xA55A && GetPc(Rsp) == Get(RspPair), "registers");
		StepRsp(1, StepType::Step);
		newState = GetRspState();
		for(int i = 0; i < 8; i++) {
			Expect(newState.V[1][i] == 0x1000 + i && newState.V[3][i] == (0x1000 + i) * 2, "vector " + std::to_string(i) + ": " + HexUtilities::ToHex(newState.V[3][i]));
		}
		_debugger->SetProgramCounter(Rsp, Get(RspCall));
		ExpectPc(Get(RspCall), "next instruction", Rsp);
		StepRsp(2, StepType::Step);
		ExpectPc(Get(RspFunction), "after the next instruction", Rsp);
		RunRspTo(Get(RspEnd));
		Done("RSP: changing registers and the next instruction");

		//Both processors: the main one waits for the RSP in a loop
		RunTo(Get(StartRsp));
		RunRspTo(Get(RspCall));
		const uint32_t loop = GetRegister("S0");
		Step(1, StepType::Step);
		const uint32_t pc = GetPc();
		Expect(pc > Get(StartRsp) && pc <= Get(StartRsp) + 16, "step of the main processor: at " + HexUtilities::ToHex32(pc));
		StepRsp(1, StepType::Step);
		Expect(GetPc(Rsp) > 0x1000 && GetRegister("S0") == loop, "step of the RSP");
		RunTo(Get(StoreCounter));
		RunRspTo(Get(RspFunction));
		Done("RSP: steps of both processors");

		//States: the console is saved after the instruction of the main processor
		RunRspTo(Get(RspLoop));
		stringstream saved;
		SaveState(saved);
		Position start = GetPosition();
		Step(1, StepType::PpuFrame);
		Position end = GetPosition();
		uint32_t memory = GetRamChecksum(_test);
		for(int i = 0; i < 3; i++) {
			if(i == 1) {
				RunRspTo(Get(RspFunction));
			}
			Expect(LoadState(saved), "state loaded");
			WaitForBreak();
			ExpectPosition(GetPosition(), start, "position after loading the state");
			Step(1, StepType::PpuFrame);
			ExpectPosition(GetPosition(), end, "position after a frame");
			Expect(GetRamChecksum(_test) == memory, "memory after a frame");
		}
		Expect(!_debugger->GetDebuggerFeatures(Rsp).StepBack, "no step back for the RSP");
		Done("RSP: states");
	}

	void CheckRspViews()
	{
		//Trace logger
		RunRspTo(Get(RspCall));
		unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
		options->Enabled = true;
		strcpy(options->Format, "[PC,h] [Disassembly][EffectiveAddress] [MemoryValue,h] | A0 [A0,8h] V1 [V1,h] V01 [V01] VCC [VCC,4h]");
		_debugger->GetTraceLogger(Rsp)->SetOptions(*options);
		_debugger->ClearExecutionTrace();
		const uint32_t number = GetRspState().R[4];
		RunRspTo(Get(RspStore) + 8);
		vector<TraceRow> rows(20);
		uint32_t rowCount = _debugger->GetExecutionTrace(rows.data(), 0, 20);
		options->Enabled = false;
		_debugger->GetTraceLogger(Rsp)->SetOptions(*options);

		const N64RspState state = GetRspState();
		string vector1;
		for(uint16_t value : state.V[1]) {
			vector1 += HexUtilities::ToHex(value);
		}
		auto getLine = [&](uint32_t pc, string text, uint32_t a0) {
			return HexUtilities::ToHex((uint16_t)pc) + " " + text + " | A0 " + HexUtilities::ToHex32(a0) + " V1 " + HexUtilities::ToHex(state.R[3]) + " V01 " + vector1 + " VCC " + HexUtilities::ToHex(state.VCC);
		};
		vector<string> expected = {
			getLine(Get(RspCall), "JAL $" + HexUtilities::ToHex((uint16_t)Get(RspFunction)) + " ", number),
			getLine(Get(RspCall) + 4, "ADDIU A0, A0, #$1 ", number),
			getLine(Get(RspFunction), "ADDIU V0, A0, #$5 ", number + 1),
			getLine(Get(RspFunction) + 4, "JR RA ", number + 1),
			getLine(Get(RspFunction) + 8, "NOP ", number + 1),
			getLine(Get(RspStore), "SW V0, #$14(ZERO) [$0014] = $" + HexUtilities::ToHex32(number + 6), number + 1),
			getLine(Get(RspStore) + 4, "LQV V01[0], #$20(ZERO) [$0020] ", number + 1),
		};
		Expect(rowCount == expected.size(), "number of rows in the trace: " + std::to_string(rowCount));
		for(size_t i = 0; i < std::min<size_t>(rowCount, expected.size()); i++) {
			string text = rows[rowCount - 1 - i].LogOutput;
			Expect(text == expected[i], "trace: " + text + ", expected " + expected[i]);
		}
		Done("RSP: trace logger");

		//Disassembly of both memories: the program is loaded at $1000
		vector<CodeLineData> lines(20);
		uint32_t lineCount = _debugger->GetDisassembler()->GetDisassemblyOutput(Rsp, Get(RspCall), lines.data(), 20);
		vector<string> text;
		for(uint32_t i = 0; i < lineCount; i++) {
			if(lines[i].Text[0]) {
				text.push_back(HexUtilities::ToHex((uint16_t)lines[i].Address) + " " + (char*)lines[i].Text);
			}
		}
		auto at = [&](uint32_t address) { return HexUtilities::ToHex((uint16_t)address) + " "; };
		vector<string> expectedText = {
			at(Get(RspCall)) + "JAL $" + HexUtilities::ToHex((uint16_t)Get(RspFunction)),
			at(Get(RspCall) + 4) + "ADDIU A0, A0, #$1",
			at(Get(RspStore)) + "SW V0, #$14(ZERO)",
			at(Get(RspStore) + 4) + "LQV V01[0], #$20(ZERO)",
			at(Get(RspStore) + 8) + "NOP",
			at(Get(RspStore) + 12) + "NOP",
			at(Get(RspStore) + 16) + "NOP",
			at(Get(RspStore) + 20) + "NOP",
			at(Get(RspPair)) + "VADD V03, V01, V01",
			at(Get(RspPair) + 4) + "LI A3, #$30",
		};
		for(size_t i = 0; i < expectedText.size(); i++) {
			string line = i < text.size() ? text[i] : "";
			Expect(line == expectedText[i], "disassembly: " + line + ", expected " + expectedText[i]);
		}

		DebugConfig& cfg = _test.Emu.GetSettings()->GetDebugConfig();
		for(int option = 0; option < 4; option++) {
			cfg.ShowUnidentifiedData = option == 1;
			cfg.DisassembleUnidentifiedData = option >= 2;
			cfg.ShowMemoryValues = option == 3;
			for(uint32_t addr = 0; addr < DebugUtilities::N64RspMemorySize; addr += 0x100) {
				uint32_t count = _debugger->GetDisassembler()->GetDisassemblyOutput(Rsp, addr, lines.data(), 20);
				Expect(count > 0, "lines at " + at(addr));
				for(uint32_t i = 1; i < count; i++) {
					Expect(lines[i].Address >= lines[i - 1].Address, "order of the lines at " + at(addr));
				}
			}
		}
		cfg.ShowUnidentifiedData = false;
		cfg.DisassembleUnidentifiedData = false;
		cfg.ShowMemoryValues = false;
		_test.OpenDebuggerWindow(true);
		Done("RSP: disassembly");
	}

public:
	DebuggerChecker(std::function<void(string, bool)> check) : _check(check) {}

	void Run(fs::path folder)
	{
		_test.Emu._isRunAheadFrame = false;
		if(!_test.Load(folder / "debug.z64", true)) {
			_check("debug.z64", false);
			return;
		}
		_debugger = _test.InitDebugger();
		_test.OpenDebuggerWindow(true);
		WaitFor([&]() { return ReadRam(Counter) > 1000; });

		CheckSteps();
		CheckVirtualMemory();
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
		CheckRsp();
		CheckRspViews();

		_debugger->Run();
		_test.Emu.StopDebugger();
		uint32_t frame = _test.Emu.GetFrameCount();
		Expect(WaitFor([&]() { return _test.Emu.GetFrameCount() > frame + 5; }), "the game doesn't go on");
		_test.Emu.Stop(false);
		Done("closed");
	}
};

//The debugger doesn't see the instructions that it already knows (see N64InstructionNeeds). Its windows must still show the same as when it sees
//them all, which the trace logger needs.
class KnownInstructionChecker
{
private:
	struct Result
	{
		vector<vector<StackFrameInfo>> Frames; //Call stack at the end of each frame
		vector<ProfiledFunction> Functions;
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
		test.Run(50);
		Debugger* debugger = test.InitDebugger();
		test.OpenDebuggerWindow(true, true);
		unique_ptr<TraceLoggerOptions> options(new TraceLoggerOptions());
		options->Enabled = seeAll;
		strcpy(options->Format, "[PC,h]");
		for(CpuType type : { CpuType::N64, CpuType::N64Rsp }) {
			debugger->GetTraceLogger(type)->SetOptions(*options);
		}

		for(int i = 0; i < 25; i++) {
			test.Run(1);
			for(CpuType type : { CpuType::N64, CpuType::N64Rsp }) {
				vector<StackFrameInfo> frames(512);
				uint32_t size = 0;
				debugger->GetCallstackManager(type)->GetCallstack(frames.data(), size);
				frames.resize(size);
				result.Frames.push_back(frames);
			}
		}

		for(CpuType type : { CpuType::N64, CpuType::N64Rsp }) {
			uint32_t functionCount = 0;
			vector<ProfiledFunction> functions(100000);
			debugger->GetCallstackManager(type)->GetProfiler()->GetProfilerData(functions.data(), functionCount);
			result.Functions.insert(result.Functions.end(), functions.begin(), functions.begin() + functionCount);
		}

		vector<CodeLineData> lines(2000);
		for(auto [type, addr] : { std::pair<CpuType, uint32_t> { CpuType::N64, 0x180 }, { CpuType::N64, 0x400 }, { CpuType::N64, 0x2000 }, { CpuType::N64, 0x4000 }, { CpuType::N64Rsp, 0x1000 } }) {
			uint32_t count = debugger->GetDisassembler()->GetDisassemblyOutput(type, addr, lines.data(), (uint32_t)lines.size());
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

		return _errors == 0;
	}
};

//The addresses that the debugger shows for each instruction must be the ones that the instruction uses
class EffectiveAddressChecker final : public IN64CoreHost
{
private:
	struct Processor
	{
		CpuType Type;
		uint32_t Pc = 0;
		uint32_t OpCode = 0;
		bool IsStarted = false;

		EffectiveAddressInfo Expected; //Of the last instruction
		std::set<uint32_t> Bytes; //Addresses that it used

		int JumpDelay = 0;
		uint32_t JumpTarget = 0;
		uint32_t JumpOpCode = 0;

		std::map<string, uint32_t> Checked; //By name of instruction
	};

	TestConsole _test;
	unique_ptr<N64Console> _console;
	N64Core* _core = nullptr;
	Processor _main { CpuType::N64 };
	Processor _rsp { CpuType::N64Rsp };
	int _errors = 0;

	//Stores of the RSP: the real accesses are found by looking at its memory
	static constexpr uint8_t Unused = 0x55;
	bool _isMemoryPrepared = false;

	static string GetName(const Processor& cpu, uint32_t opCode)
	{
		string text = N64DisUtils::Disassemble(0, opCode, cpu.Type);
		return text.substr(0, text.find(' '));
	}

	void Error(const Processor& cpu, string message)
	{
		if(++_errors <= 20) {
			std::cout << "  " << HexUtilities::ToHex32(cpu.Pc) << " " << N64DisUtils::Disassemble(cpu.Pc, cpu.OpCode, cpu.Type) << ": " << message << ", shown: " << HexUtilities::ToHex32((uint32_t)cpu.Expected.Address) << ", " << (int)cpu.Expected.ValueSize << " bytes\n";
		}
	}

	static void ProcessAccess(Processor& cpu, uint32_t position, uint8_t size, bool isDma)
	{
		for(int i = 0; i < size && !isDma; i++) {
			cpu.Bytes.insert(position + i);
		}
	}

	static string GetList(const std::set<uint32_t>& bytes)
	{
		string text;
		for(uint32_t address : bytes) {
			text += " " + HexUtilities::ToHex(address);
		}
		return text;
	}

	//The instruction is complete
	void CheckAccesses(Processor& cpu)
	{
		const string name = GetName(cpu, cpu.OpCode);
		if(!cpu.IsStarted) {
			return;
		} else if(cpu.Expected.Address < 0) {
			if(!cpu.Bytes.empty()) {
				Error(cpu, "uses addresses" + GetList(cpu.Bytes));
			}
			return;
		} else if(cpu.Bytes.empty()) {
			if(name != "SC" && name != "SCD" && name != "LRV" && name != "SRV" && cpu.Expected.ValueSize > 0) {
				Error(cpu, "no memory access");
			}
			return;
		}

		const uint32_t start = (uint32_t)cpu.Expected.Address;
		const uint32_t first = *cpu.Bytes.begin();
		const uint32_t last = *cpu.Bytes.rbegin();
		bool ok;
		if(name == "LWL" || name == "LWR" || name == "SWL" || name == "SWR" || name == "LDL" || name == "LDR" || name == "SDL" || name == "SDR") {
			ok = first >= start && last < start + cpu.Expected.ValueSize; //A part of the value
		} else if(cpu.Expected.ValueSize > 0) {
			ok = first == start && last == start + cpu.Expected.ValueSize - 1 && cpu.Bytes.size() == cpu.Expected.ValueSize;
		} else if(cpu.Type == CpuType::N64) {
			ok = first == start; //Registers
		} else {
			//Vectors: these use the 16 bytes around the address in many different ways
			ok = first + 16 > start && last <= start + 16;
		}
		if(!ok) {
			Error(cpu, "uses addresses" + GetList(cpu.Bytes));
		} else {
			cpu.Checked[name]++;
		}
	}

	void CheckRspStore()
	{
		if(!_isMemoryPrepared) {
			return;
		}
		_isMemoryPrepared = false;
		std::set<uint32_t> written;
		vector<uint8_t> memory(0x1000);
		_core->ReadMemory(N64MemoryId::RspDmem, 0, 0x1000, memory.data());
		for(uint32_t i = 0x60; i < 0x180; i++) {
			if(memory[i] != Unused) {
				written.insert(i);
			}
		}
		if(written != _rsp.Bytes) {
			Error(_rsp, "writes to" + GetList(written) + ", reported:" + GetList(_rsp.Bytes));
		}
	}

	//Target of a jump, from the text that the debugger shows. Returns false when this isn't a jump.
	static bool GetTarget(const Processor& cpu, uint64_t pc, const N64Registers& regs, uint64_t& target, bool& isTaken)
	{
		const uint32_t opCode = cpu.OpCode;
		const bool isMain = cpu.Type == CpuType::N64;
		const int64_t rs = regs.R[(opCode >> 21) & 0x1F];
		const int64_t rt = regs.R[(opCode >> 16) & 0x1F];
		isTaken = true;
		switch(opCode >> 26) {
			case 0x00:
				target = rs;
				return (opCode & 0x3E) == 0x08; //JR, JALR

			case 0x01: {
				const uint32_t code = (opCode >> 16) & 0x1F;
				if((code & 0x0E) != 0 && (!isMain || (code & 0x0C) != 0)) {
					return false;
				}
				isTaken = code & 1 ? rs >= 0 : rs < 0;
				break;
			}

			case 0x02:
			case 0x03: break;
			case 0x04:
			case 0x14: isTaken = rs == rt; break;
			case 0x05:
			case 0x15: isTaken = rs != rt; break;
			case 0x06:
			case 0x16: isTaken = rs <= 0; break;
			case 0x07:
			case 0x17: isTaken = rs > 0; break;
			case 0x11:
				if((opCode & 0x03E00000) != 0x01000000) {
					return false;
				}
				isTaken = ((regs.FpuControl >> 23) & 1) == ((opCode >> 16) & 1);
				break;
			default: return false;
		}
		string text = N64DisUtils::Disassemble((uint32_t)pc, opCode, cpu.Type);
		target = (uint64_t)(int32_t)HexUtilities::FromHex(text.substr(text.rfind('$') + 1));
		return true;
	}

	void ProcessInstruction(Processor& cpu, uint32_t position, uint32_t opCode, const N64Registers& regs, const BaseState& state)
	{
		const bool isMain = cpu.Type == CpuType::N64;
		CheckAccesses(cpu);
		if(cpu.JumpDelay > 0 && --cpu.JumpDelay == 0) {
			if(cpu.JumpTarget != position) {
				Error(cpu, "after " + GetName(cpu, cpu.JumpOpCode) + ": the target is " + HexUtilities::ToHex32(cpu.JumpTarget) + ", now at " + HexUtilities::ToHex32(position));
			} else {
				cpu.Checked[GetName(cpu, cpu.JumpOpCode)]++;
			}
		}

		cpu.IsStarted = true;
		cpu.Bytes.clear();
		cpu.Pc = position;
		cpu.OpCode = opCode;
		cpu.Expected = N64DisUtils::GetEffectiveAddress(opCode, state, cpu.Type, _console.get());

		uint64_t target = 0;
		bool isTaken = false;
		const bool isJump = GetTarget(cpu, regs.PC, regs, target, isTaken);
		if(isJump) {
			const uint64_t next = isTaken ? target : regs.PC + 8;
			const bool isLikely = isMain && ((opCode >> 26) >= 0x14 || ((opCode >> 26) == 0x01 && (opCode & 0x00020000)) || ((opCode >> 26) == 0x11 && (opCode & 0x00020000)));
			cpu.JumpTarget = isMain ? _console->GetPosition(next) : 0x1000 | (next & 0xFFF);
			cpu.JumpOpCode = opCode;
			cpu.JumpDelay = isLikely && !isTaken ? 1 : 2;
			if(cpu.JumpTarget >= DebugUtilities::N64MemorySize) {
				cpu.JumpDelay = 0; //Not in the virtual memory yet
			}
		}
		if(N64DisUtils::IsJump(opCode, cpu.Type) != isJump) {
			Error(cpu, isJump ? "isn't a jump" : "is a jump");
		}
		if(!N64DisUtils::IsValid(opCode, cpu.Type)) {
			Error(cpu, "unknown instruction");
		}
	}

public:
	void ProcessMemoryMoved() override {}
	void ProcessLogMessage(bool isError, const char* message) override {}
	void ProcessRead(uint32_t address, uint32_t& value, uint8_t size, bool isDma) override { ProcessAccess(_main, DebugUtilities::GetN64PhysicalPosition(address), size, isDma); }
	void ProcessWrite(uint32_t address, uint32_t& value, uint8_t size, bool isDma) override { ProcessAccess(_main, DebugUtilities::GetN64PhysicalPosition(address), size, isDma); }
	void ProcessRspRead(uint32_t address, uint32_t value, uint8_t size, bool isDma) override { ProcessAccess(_rsp, address, size, isDma); }
	void ProcessRspWrite(uint32_t address, uint32_t value, uint8_t size, bool isDma) override { ProcessAccess(_rsp, address, size, isDma); }
	void ProcessInterrupt(uint32_t returnAddress, uint32_t address, bool isInterrupt) override
	{
		_main.JumpDelay = 0;
		_main.Bytes.clear();
		_main.Expected = {};
	}

	uint8_t ProcessInstruction(uint32_t address, uint32_t opCode) override
	{
		const N64Registers regs = _core->GetRegisters();
		N64CpuState state = {};
		memcpy(state.R, regs.R, sizeof(state.R));
		ProcessInstruction(_main, DebugUtilities::GetN64PhysicalPosition(address), opCode, regs, state);
		return N64InstructionNeeds::SeeAgain | N64InstructionNeeds::SeeNext;
	}

	uint8_t ProcessRspInstruction(uint32_t address, uint32_t opCode) override
	{
		CheckRspStore();
		N64RspRegisters rspRegs = _core->GetRspRegisters();
		N64Registers regs;
		N64RspState state = {};
		memcpy(state.R, rspRegs.R, sizeof(state.R));
		for(int i = 0; i < 32; i++) {
			regs.R[i] = (uint64_t)(int32_t)rspRegs.R[i];
		}
		regs.PC = address;
		ProcessInstruction(_rsp, address, opCode, regs, state);

		const uint32_t start = (uint32_t)_rsp.Expected.Address;
		if(GetName(_rsp, opCode)[0] == 'S' && _rsp.Expected.Address >= 0x80 && start < 0x160) {
			//(The next instruction of the program doesn't read this)
			for(uint32_t i = 0x60; i < 0x180; i++) {
				_core->WriteMemory(N64MemoryId::RspDmem, i, Unused);
			}
			for(int i = 0; i < 8; i++) {
				rspRegs.V[8][i] = rspRegs.V[9][i] = rspRegs.V[10][i] = rspRegs.V[11][i] = rspRegs.V[12][i] = rspRegs.V[13][i] = rspRegs.V[14][i] = rspRegs.V[15][i] = 0x1122;
			}
			rspRegs.R[7] = 0x11223344;
			_core->SetRspRegisters(rspRegs);
			_isMemoryPrepared = true;
		}
		return N64InstructionNeeds::SeeAgain | N64InstructionNeeds::SeeNext;
	}

	bool HasError() { return _errors > 0; }

	//All the instructions that use an address
	string GetMissingInstructions()
	{
		string missing;
		auto check = [&](const Processor& cpu, string prefix, std::initializer_list<const char*> names) {
			for(const char* name : names) {
				if(cpu.Checked.find(name) == cpu.Checked.end()) {
					missing += " " + prefix + name;
				}
			}
		};
		check(_main, "", { "LB", "LBU", "LH", "LHU", "LW", "LWU", "LD", "LWL", "LWR", "LDL", "LDR", "LL", "SC", "LLD", "SCD", "LWC1", "LDC1", "SB", "SH", "SW", "SD", "SWL", "SWR", "SDL", "SDR", "SWC1", "SDC1" });
		check(_main, "", { "J", "JAL", "JR", "JALR", "B", "BAL", "BEQ", "BNE", "BEQZ", "BNEZ", "BLEZ", "BGTZ", "BLTZ", "BGEZ", "BLTZAL", "BGEZAL", "BEQL", "BNEL", "BEQZL", "BNEZL", "BLEZL", "BGTZL", "BLTZL", "BGEZL", "BLTZALL", "BGEZALL", "BC1F", "BC1T", "BC1FL", "BC1TL" });
		check(_rsp, "RSP: ", { "LB", "LBU", "LH", "LHU", "LW", "SB", "SH", "SW", "LBV", "LSV", "LLV", "LDV", "LQV", "LRV", "LPV", "LUV", "LHV", "LFV", "LTV", "SBV", "SSV", "SLV", "SDV", "SQV", "SRV", "SPV", "SUV", "SHV", "SFV", "STV" });
		check(_rsp, "RSP: ", { "J", "JAL", "JR", "B", "BAL", "BEQ", "BNE", "BEQZ", "BNEZ", "BLEZ", "BGTZ", "BLTZ", "BGEZ", "BLTZAL", "BGEZAL" });
		return missing;
	}

	bool Run(fs::path program, uint32_t frameCount)
	{
		vector<char> data = ReadFile(program);
		N64Settings settings;
		settings.Rom.assign(data.begin(), data.end());
		_console.reset(new N64Console(&_test.Emu));
		_console->_core = N64Core::ConvertRom(settings.Rom) ? N64Core::Create(this, settings) : nullptr;
		_core = _console->_core.get();
		if(!_core) {
			return false;
		}
		for(Processor* cpu : { &_main, &_rsp }) {
			cpu->IsStarted = false;
			cpu->JumpDelay = 0;
			cpu->Expected = {};
			cpu->Bytes.clear();
		}
		N64Input input;
		N64Frame frame;
		for(uint32_t i = 0; i < frameCount; i++) {
			//(The start: the cartridge's boot program)
			if(i == 0 || i == 20) {
				_core->SetHooks({ i >= 20, i >= 20, i >= 20, i >= 20 });
			}
			_core->RunFrame(input, frame);
		}
		_console.reset();
		_core = nullptr;
		return true;
	}
};
