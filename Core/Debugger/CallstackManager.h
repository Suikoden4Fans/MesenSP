#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"

class Debugger;
class Profiler;
class IDebugger;

class CallstackManager
{
private:
	Debugger* _debugger;
	deque<StackFrameInfo> _callstack;
	unique_ptr<Profiler> _profiler;

	void RemoveLastFrame();

public:
	CallstackManager(Debugger* debugger, IDebugger* cpuDebugger);
	~CallstackManager();

	void Push(AddressInfo& src, uint32_t srcAddr, AddressInfo& dest, uint32_t destAddr, AddressInfo& ret, uint32_t returnAddress, uint32_t returnStackPointer, StackFrameFlags flags);
	void Pop(AddressInfo& dest, uint32_t destAddr, uint32_t stackPointer);

	//The address of the last function wasn't known when it was called (Nintendo 64: its page wasn't in the processor's table)
	void SetLastTarget(AddressInfo& dest, uint32_t destAddr);

	void PushHalted();
	void PopHalted();

	__forceinline bool IsReturnAddrMatch(uint32_t destAddr)
	{
		if(_callstack.empty()) {
			return false;
		}

		for(auto itt = _callstack.rbegin(); itt != _callstack.rend(); itt++) {
			if((*itt).Return == destAddr) {
				return true;
			}
		}

		return false;
	}

	void GetCallstack(StackFrameInfo* callstackArray, uint32_t& callstackSize);
	int32_t GetReturnAddress();
	int32_t GetLastTarget();
	int64_t GetReturnStackPointer();
	Profiler* GetProfiler();

	void Clear();
};