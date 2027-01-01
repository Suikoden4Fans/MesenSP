#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include "N64Core.h"
#include "N64Engine.h"

struct N64Core::Impl
{
	IN64CoreHost* Host = nullptr;
	N64Settings Settings;
	N64RomInfo RomInfo;
	bool IsPal = false;
	N64SaveType SaveType = N64SaveType::None;
	bool HasGraphics = true;
	double Fps = 60;
	uint64_t Clock = 0;

	N64DeviceType Devices[N64Input::DeviceCount] = {};
	N64PakType Paks[N64Input::DeviceCount] = {};
	N64VideoSettings Video;
	std::vector<Cheat> Cheats;

	//Only while the engine is used by another console
	std::vector<uint8_t> StoredState;
	std::vector<uint8_t> StoredSave;
	std::vector<uint8_t> StoredPaks[N64Input::DeviceCount];
	std::vector<uint8_t> StoredClock;

	struct FrozenByte
	{
		N64MemoryId Memory;
		uint32_t Offset;
	};
	std::vector<FrozenByte> StoredFrozenBytes;

	Hooks ActiveHooks;
	void UpdateHooks();

	bool Load();
	bool Activate();
	void Suspend();
	void SelectDevice(int device, N64DeviceType type, N64PakType pak);

	bool WriteState(std::vector<uint8_t>& out);
	bool ReadState(const uint8_t* data, uint32_t size);
};

//The console that is in the engine, and the one that is running a frame
static N64Core::Impl* activeCore = nullptr;
static std::atomic<N64Core::Impl*> runningCore { nullptr };
static std::recursive_timed_mutex engineMutex;

class N64EngineLock
{
private:
	bool _isLocked = false;
	bool _hasAccess = false;

public:
	N64EngineLock(const N64Core::Impl* core)
	{
		for(int i = 0; i < 500 && !_hasAccess; i++) {
			_isLocked = engineMutex.try_lock_for(std::chrono::milliseconds(10));
			//The debugger can stop a console in the middle of a frame: other threads can use this console then
			_hasAccess = _isLocked || runningCore == core;
		}
		if(_hasAccess) {
			N64Engine::SetThread();
		}
	}

	~N64EngineLock()
	{
		if(_isLocked) {
			engineMutex.unlock();
		}
	}

	bool HasAccess() { return _hasAccess; }
};

static void LogMessage(void* context, bool isError, const char* message)
{
	((N64Core::Impl*)context)->Host->ProcessLogMessage(isError, message);
}

static IN64CoreHost* GetHost(void* context)
{
	return ((N64Core::Impl*)context)->Host;
}

static N64Engine::DebugHost GetDebugHost(N64Core::Impl* core)
{
	N64Engine::DebugHost out;
	out.Context = core;
	out.ProcessInstruction = [](void* context, uint32_t address, uint32_t opCode) { return GetHost(context)->ProcessInstruction(address, opCode); };
	out.ProcessInterrupt = [](void* context, uint32_t returnAddress, uint32_t address, bool isInterrupt) { GetHost(context)->ProcessInterrupt(returnAddress, address, isInterrupt); };
	out.ProcessRead = [](void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma) {
		GetHost(context)->ProcessRead(address, value, size, isDma);
		return value;
	};
	out.ProcessWrite = [](void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma) {
		GetHost(context)->ProcessWrite(address, value, size, isDma);
		return value;
	};
	out.ProcessRspInstruction = [](void* context, uint32_t address, uint32_t opCode) { return GetHost(context)->ProcessRspInstruction(address, opCode); };
	out.ProcessRspRead = [](void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma) { GetHost(context)->ProcessRspRead(address, value, size, isDma); };
	out.ProcessRspWrite = [](void* context, uint32_t address, uint32_t value, uint8_t size, bool isDma) { GetHost(context)->ProcessRspWrite(address, value, size, isDma); };
	return out;
}

static std::vector<uint8_t> ReadAll(N64MemoryId id)
{
	uint32_t size = 0;
	N64Engine::GetMemory(id, size);
	std::vector<uint8_t> data(size);
	if(size > 0) {
		N64Engine::ReadMemory(id, 0, size, data.data());
	}
	return data;
}

static void WriteAll(N64MemoryId id, const std::vector<uint8_t>& data)
{
	uint32_t size = 0;
	N64Engine::GetMemory(id, size);
	for(uint32_t i = 0; i < std::min<uint32_t>(size, (uint32_t)data.size()); i++) {
		N64Engine::WriteMemory(id, i, data[i]);
	}
}

static N64MemoryId GetPakId(int port)
{
	return (N64MemoryId)((int)N64MemoryId::ControllerPak1 + port);
}

N64Core::N64Core()
{
	_impl.reset(new Impl());
}

N64Core::~N64Core()
{
	std::lock_guard<std::recursive_timed_mutex> lock(engineMutex);
	N64Engine::SetThread();
	if(activeCore == _impl.get()) {
		N64Engine::Unload();
		N64Engine::SetHost({});
		activeCore = nullptr;
	}
}

//From the console's order to the engine's
static void SwapWords(std::vector<uint8_t>& data)
{
	data.resize((data.size() + 15) & ~15, 0xFF);
	for(size_t i = 0; i < data.size(); i += 4) {
		std::swap(data[i], data[i + 3]);
		std::swap(data[i + 1], data[i + 2]);
	}
}

std::unique_ptr<N64Core> N64Core::Create(IN64CoreHost* host, N64Settings& settings)
{
	std::unique_ptr<N64Core> core(new N64Core());
	Impl* impl = core->_impl.get();
	impl->Host = host;
	impl->Settings = std::move(settings);
	impl->RomInfo = ReadRomInfo(impl->Settings.Rom);
	SwapWords(impl->Settings.Rom);
	impl->IsPal = impl->Settings.Region == N64Region::Auto ? impl->RomInfo.IsPal : impl->Settings.Region == N64Region::Pal;
	impl->SaveType = impl->Settings.SaveType == N64SaveType::Auto ? impl->RomInfo.SaveType : impl->Settings.SaveType;

	N64EngineLock lock(impl);
	if(!lock.HasAccess()) {
		host->ProcessLogMessage(true, "Another Nintendo 64 game is stopped in the debugger.");
		return nullptr;
	}

	if(activeCore) {
		activeCore->Suspend();
		N64Engine::Unload();
		activeCore = nullptr;
	}
	if(!impl->Load()) {
		N64Engine::Unload();
		N64Engine::SetHost({});
		return nullptr;
	}

	activeCore = impl;
	return core;
}

//Turns the console on
bool N64Core::Impl::Load()
{
	N64Engine::SetHost({ this, LogMessage });
	N64Engine::SetDebugHost(GetDebugHost(this));
	N64Engine::SetInstructionHooks(false, false);
	N64Engine::SetAccessHooks(false, false);
	N64Engine::SetVideoSettings(Video);

	N64Engine::Options options = {};
	options.Rom = &Settings.Rom;
	options.Info = &RomInfo;
	options.IsPal = IsPal;
	options.SaveType = SaveType;
	options.ExpansionPak = Settings.ExpansionPak;
	if(!N64Engine::Load(options)) {
		return false;
	}
	HasGraphics = N64Engine::HasGraphics();
	N64Engine::SetVideoSettings(Video);
	N64Engine::SetCheats(Cheats);
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		N64Engine::SetDevice(i, Devices[i], Paks[i]);
	}
	return true;
}

//Keeps everything that is in the engine, so that another console can use it
void N64Core::Impl::Suspend()
{
	StoredState.clear();
	WriteState(StoredState);
	StoredSave = ReadAll(N64MemoryId::SaveRam);
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		StoredPaks[i] = ReadAll(GetPakId(i));
	}
	StoredClock = N64Engine::GetClockData();
	Clock = N64Engine::GetClock();
	Fps = N64Engine::GetFps();

	StoredFrozenBytes.clear();
	for(N64MemoryId id : { N64MemoryId::WorkRam, N64MemoryId::RspDmem, N64MemoryId::RspImem }) {
		uint32_t size = 0;
		N64Engine::GetMemory(id, size);
		std::unique_ptr<bool[]> frozen(new bool[size]);
		N64Engine::GetFrozen(id, 0, size, frozen.get());
		for(uint32_t i = 0; i < size; i++) {
			if(frozen[i]) {
				StoredFrozenBytes.push_back({ id, i });
			}
		}
	}
	N64Engine::ClearFrozen();
}

//Puts this console in the engine
bool N64Core::Impl::Activate()
{
	if(activeCore == this) {
		return true;
	}

	if(activeCore) {
		activeCore->Suspend();
		N64Engine::Unload();
		activeCore = nullptr;
	}
	if(!Load()) {
		return false;
	}

	activeCore = this;
	UpdateHooks();
	Host->ProcessMemoryMoved();
	if(!ReadState(StoredState.data(), (uint32_t)StoredState.size())) {
		Host->ProcessLogMessage(true, "The game can't continue.");
	}
	StoredState.clear();
	StoredState.shrink_to_fit();
	for(FrozenByte& frozen : StoredFrozenBytes) {
		N64Engine::SetFrozen(frozen.Memory, frozen.Offset, 1, true);
	}
	StoredFrozenBytes.clear();
	return true;
}

const N64RomInfo& N64Core::GetRomInfo()
{
	return _impl->RomInfo;
}

bool N64Core::IsPal()
{
	return _impl->IsPal;
}

N64SaveType N64Core::GetSaveType()
{
	return _impl->SaveType;
}

bool N64Core::HasGraphics()
{
	return _impl->HasGraphics;
}

double N64Core::GetFps()
{
	return activeCore == _impl.get() ? N64Engine::GetFps() : _impl->Fps;
}

uint64_t N64Core::GetClock()
{
	return activeCore == _impl.get() ? N64Engine::GetClock() : _impl->Clock;
}

void N64Core::GetScreenPosition(uint32_t& line, uint32_t& clock)
{
	line = 0;
	clock = 0;
	if(activeCore == _impl.get()) {
		N64Engine::GetScreenPosition(line, clock);
	}
}

void N64Core::Impl::SelectDevice(int device, N64DeviceType type, N64PakType pak)
{
	if(type != N64DeviceType::Controller) {
		pak = N64PakType::None;
	}
	if(Devices[device] != type || Paks[device] != pak) {
		Devices[device] = type;
		Paks[device] = pak;
		N64Engine::SetDevice(device, type, pak);
		Host->ProcessMemoryMoved();
	}
}

bool N64Core::RunFrame(const N64Input& input, N64Frame& frame)
{
	N64EngineLock lock(_impl.get());
	if(!lock.HasAccess() || !_impl->Activate()) {
		return false;
	}

	for(int i = 0; i < N64Input::DeviceCount; i++) {
		_impl->SelectDevice(i, input.Devices[i].Type, input.Devices[i].Pak);
		N64Engine::SetInput(i, input.Devices[i]);
	}

	runningCore = _impl.get();
	N64Engine::RunFrame(frame);
	runningCore = nullptr;
	return true;
}

void N64Core::Reset()
{
	N64EngineLock lock(_impl.get());
	if(lock.HasAccess() && _impl->Activate()) {
		N64Engine::Reset();
	}
}

void N64Core::SetVideoSettings(const N64VideoSettings& settings)
{
	if(!(_impl->Video == settings)) {
		N64EngineLock lock(_impl.get());
		if(lock.HasAccess()) {
			_impl->Video = settings;
			if(activeCore == _impl.get()) {
				N64Engine::SetVideoSettings(settings);
			}
		}
	}
}

uint8_t* N64Core::GetMemory(N64MemoryId id, uint32_t& size)
{
	size = 0;
	return activeCore == _impl.get() ? N64Engine::GetMemory(id, size) : nullptr;
}

uint8_t N64Core::ReadMemory(N64MemoryId id, uint32_t offset)
{
	uint8_t value = 0;
	ReadMemory(id, offset, 1, &value);
	return value;
}

void N64Core::ReadMemory(N64MemoryId id, uint32_t offset, uint32_t count, uint8_t* out)
{
	if(activeCore == _impl.get()) {
		N64Engine::ReadMemory(id, offset, count, out);
	} else {
		memset(out, 0, count);
	}
}

void N64Core::WriteMemory(N64MemoryId id, uint32_t offset, uint8_t value)
{
	if(activeCore == _impl.get()) {
		N64Engine::WriteMemory(id, offset, value);
	}
}

void N64Core::SetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool isFrozen)
{
	if(activeCore == _impl.get()) {
		N64Engine::SetFrozen(id, offset, count, isFrozen);
	}
}

void N64Core::GetFrozen(N64MemoryId id, uint32_t offset, uint32_t count, bool* out)
{
	if(activeCore == _impl.get()) {
		N64Engine::GetFrozen(id, offset, count, out);
	} else {
		memset(out, 0, count * sizeof(bool));
	}
}

//---- Debugger ----

void N64Core::Impl::UpdateHooks()
{
	N64Engine::SetInstructionHooks(ActiveHooks.Instructions, ActiveHooks.RspInstructions);
	N64Engine::SetAccessHooks(ActiveHooks.Accesses, ActiveHooks.RspAccesses);
}

void N64Core::SetHooks(const Hooks& hooks)
{
	_impl->ActiveHooks = hooks;
	if(activeCore == _impl.get()) {
		_impl->UpdateHooks();
	}
}

N64Registers N64Core::GetRegisters()
{
	return activeCore == _impl.get() ? N64Engine::GetRegisters() : N64Registers();
}

void N64Core::SetRegisters(const N64Registers& regs)
{
	if(activeCore == _impl.get()) {
		N64Engine::SetRegisters(regs);
	}
}

uint64_t N64Core::GetRegister(int id)
{
	return activeCore == _impl.get() ? N64Engine::GetRegister(id) : 0;
}

uint32_t N64Core::GetInstructionAddress()
{
	return activeCore == _impl.get() ? N64Engine::GetInstructionAddress() : 0;
}

uint64_t N64Core::GetInstructionClock()
{
	return activeCore == _impl.get() ? N64Engine::GetInstructionClock() : 0;
}

uint32_t N64Core::GetPhysicalAddress(uint64_t address)
{
	return activeCore == _impl.get() ? N64Engine::GetPhysicalAddress(address) : 0xFFFFFFFF;
}

uint32_t N64Core::GetProgramCounter()
{
	return activeCore == _impl.get() ? N64Engine::GetProgramCounter() : 0xFFFFFFFF;
}

void N64Core::SetProgramCounter(uint32_t physicalAddress)
{
	if(activeCore == _impl.get()) {
		N64Engine::SetProgramCounter(physicalAddress);
	}
}

N64RspRegisters N64Core::GetRspRegisters()
{
	return activeCore == _impl.get() ? N64Engine::GetRspRegisters() : N64RspRegisters();
}

void N64Core::SetRspRegisters(const N64RspRegisters& regs)
{
	if(activeCore == _impl.get()) {
		N64Engine::SetRspRegisters(regs);
	}
}

uint32_t N64Core::GetRspRegister(int id)
{
	return activeCore == _impl.get() ? N64Engine::GetRspRegister(id) : 0;
}

uint32_t N64Core::GetRspProgramCounter()
{
	return activeCore == _impl.get() ? N64Engine::GetRspProgramCounter() : 0;
}

bool N64Core::IsRspHalted()
{
	return activeCore != _impl.get() || N64Engine::IsRspHalted();
}

void N64Core::SetRspProgramCounter(uint32_t address)
{
	if(activeCore == _impl.get()) {
		N64Engine::SetRspProgramCounter(address);
	}
}

void N64Core::NeedInstructions(bool isRsp)
{
	if(activeCore == _impl.get()) {
		N64Engine::NeedInstructions(isRsp);
	}
}

void N64Core::ForgetInstructions()
{
	if(activeCore == _impl.get()) {
		N64Engine::ForgetInstructions();
	}
}

bool N64Core::IsStateLoaded()
{
	return activeCore == _impl.get() && N64Engine::IsStateLoaded();
}

//---- Saves ----

std::vector<uint8_t> N64Core::GetSaveData()
{
	N64EngineLock lock(_impl.get());
	return activeCore == _impl.get() ? ReadAll(N64MemoryId::SaveRam) : _impl->StoredSave;
}

void N64Core::SetSaveData(const std::vector<uint8_t>& data)
{
	N64EngineLock lock(_impl.get());
	if(lock.HasAccess() && activeCore == _impl.get()) {
		WriteAll(N64MemoryId::SaveRam, data);
	}
}

std::vector<uint8_t> N64Core::GetControllerPak(int port)
{
	N64EngineLock lock(_impl.get());
	return activeCore == _impl.get() ? ReadAll(GetPakId(port)) : _impl->StoredPaks[port];
}

void N64Core::SetControllerPak(int port, const std::vector<uint8_t>& data)
{
	N64EngineLock lock(_impl.get());
	if(lock.HasAccess() && activeCore == _impl.get()) {
		WriteAll(GetPakId(port), data);
	}
}

std::vector<uint8_t> N64Core::GetClockData()
{
	N64EngineLock lock(_impl.get());
	return activeCore == _impl.get() ? N64Engine::GetClockData() : _impl->StoredClock;
}

void N64Core::SetClockData(const std::vector<uint8_t>& data)
{
	N64EngineLock lock(_impl.get());
	if(lock.HasAccess() && activeCore == _impl.get()) {
		N64Engine::SetClockData(data);
	}
}

void N64Core::SetCheats(const std::vector<Cheat>& cheats)
{
	N64EngineLock lock(_impl.get());
	_impl->Cheats = cheats;
	if(lock.HasAccess() && activeCore == _impl.get()) {
		N64Engine::SetCheats(cheats);
	}
}

//---- States: a header with what isn't in the engine's state, then the engine's state ----

static constexpr uint32_t StateVersion = 1;

bool N64Core::Impl::WriteState(std::vector<uint8_t>& out)
{
	auto write = [&](uint64_t value, int size) {
		for(int i = 0; i < size; i++) {
			out.push_back((uint8_t)(value >> (i * 8)));
		}
	};
	write(StateVersion, 4);
	write(Settings.ExpansionPak, 1);
	write(IsPal, 1);
	write((uint64_t)SaveType, 1);
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		write((uint64_t)Devices[i], 1);
		write((uint64_t)Paks[i], 1);
	}
	N64Engine::SaveState(out);
	return true;
}

bool N64Core::Impl::ReadState(const uint8_t* data, uint32_t size)
{
	static constexpr uint32_t headerSize = 4 + 3 + N64Input::DeviceCount * 2;
	if(size < headerSize || data[0] != StateVersion || data[1] || data[2] || data[3]) {
		return false;
	}
	const uint8_t* header = data + 4;
	if((header[0] != 0) != Settings.ExpansionPak || (header[1] != 0) != IsPal || header[2] != (uint8_t)SaveType) {
		Host->ProcessLogMessage(true, "This state was saved with other settings (Expansion Pak, region or type of save).");
		return false;
	}
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		SelectDevice(i, (N64DeviceType)std::min<uint8_t>(header[3 + i * 2], (uint8_t)N64DeviceType::Mouse), (N64PakType)std::min<uint8_t>(header[4 + i * 2], (uint8_t)N64PakType::RumblePak));
	}
	return N64Engine::LoadState(data + headerSize, size - headerSize);
}

bool N64Core::SaveState(std::vector<uint8_t>& out)
{
	N64EngineLock lock(_impl.get());
	if(activeCore == _impl.get()) {
		return lock.HasAccess() && _impl->WriteState(out);
	}
	out.insert(out.end(), _impl->StoredState.begin(), _impl->StoredState.end());
	return true;
}

bool N64Core::LoadState(const uint8_t* data, uint32_t size)
{
	N64EngineLock lock(_impl.get());
	return lock.HasAccess() && _impl->Activate() && _impl->ReadState(data, size);
}
