#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"

class Debugger;
class IDebugger;

struct ProfiledFunction
{
	uint64_t ExclusiveCycles = 0;
	uint64_t InclusiveCycles = 0;
	uint64_t CallCount = 0;
	uint64_t MinCycles = UINT64_MAX;
	uint64_t MaxCycles = 0;
	AddressInfo Address = {};
	StackFrameFlags Flags = {};
};

class Profiler
{
private:
	Debugger* _debugger = nullptr;
	IDebugger* _cpuDebugger = nullptr;

	unordered_map<int32_t, ProfiledFunction> _functions;

	//(The elements of _functions stay at the same place)
	deque<ProfiledFunction*> _functionStack;
	deque<StackFrameFlags> _stackFlags;
	deque<uint64_t> _cycleCountStack;

	uint64_t _currentCycleCount = 0;
	uint64_t _prevMasterClock = 0;
	ProfiledFunction* _currentFunction = nullptr;

	uint64_t _prevUsageCycleCount = 0;
	uint64_t _prevUsageHaltedCycles = 0;
	uint32_t _prevCpuUsage = 0;

	void InternalReset();
	void UpdateCycles();
	ProfiledFunction* GetFunction(AddressInfo& addr);

public:
	Profiler(Debugger* debugger, IDebugger* cpuDebugger);
	~Profiler();

	void StackFunction(AddressInfo& addr, StackFrameFlags stackFlag);
	void UnstackFunction();

	void RecordSample(AddressInfo addr);

	void UpdateCpuUsage();

	void Reset();
	void ResetState();

	void GetProfilerData(ProfiledFunction* profilerData, uint32_t& functionCount);
	uint32_t GetCpuUsage() { return _prevCpuUsage; }
};