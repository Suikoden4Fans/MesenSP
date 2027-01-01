#include "pch.h"
#include <chrono>
#include <thread>
#include "N64/N64Console.h"
#include "N64/N64ControlManager.h"
#include "N64/N64DefaultVideoFilter.h"
#include "N64/Debugger/N64Debugger.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/ITraceLogger.h"
#include "Debugger/ScriptManager.h"
#include "Shared/BatteryManager.h"
#include "Shared/CheatManager.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/EventType.h"
#include "Shared/KeyManager.h"
#include "Shared/MemoryType.h"
#include "Shared/MessageManager.h"
#include "Shared/NotificationManager.h"
#include "Shared/RenderedFrame.h"
#include "Shared/RewindManager.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Video/VideoDecoder.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/Serializer.h"
#include "Utilities/sha1.h"
#include "Utilities/VirtualFile.h"

N64Console::N64Console(Emulator* emu)
{
	_emu = emu;
}

N64Console::~N64Console()
{
	if(_vibration) {
		KeyManager::SetForceFeedback(0);
	}
}

LoadRomResult N64Console::LoadRom(VirtualFile& romFile)
{
	N64Settings settings;
	if(!romFile.ReadFile(settings.Rom) || !N64Core::ConvertRom(settings.Rom)) {
		return LoadRomResult::UnknownType;
	}

	N64RomInfo info = N64Core::ReadRomInfo(settings.Rom);
	LogRomInfo(romFile, info);

	N64Config& cfg = _emu->GetSettings()->GetN64Config();
	settings.Region = (N64Region)cfg.Region;
	settings.SaveType = (N64SaveType)cfg.SaveType;
	settings.ExpansionPak = cfg.ExpansionPak;

	_core = N64Core::Create(this, settings);
	if(!_core) {
		return LoadRomResult::Failure;
	}
	if(!_core->HasGraphics()) {
		MessageManager::DisplayMessage("Nintendo 64", "This computer has no graphics card with Vulkan (or its driver is too old): most games have no picture.");
	}
	_core->SetVideoSettings(GetVideoSettings());

	_saveName = FolderUtilities::GetFilename(romFile.GetFileName(), false);
	LoadBattery();
	RegisterMemory();
	_controlManager.reset(new N64ControlManager(_emu));
	UpdateCheats();
	UpdateFrameBuffer({});
	return LoadRomResult::Success;
}

static const char* GetSaveTypeName(N64SaveType type)
{
	switch(type) {
		case N64SaveType::Eeprom4K: return "EEPROM (4 Kbit)";
		case N64SaveType::Eeprom16K: return "EEPROM (16 Kbit)";
		case N64SaveType::Sram: return "SRAM";
		case N64SaveType::Sram96K: return "SRAM (96 KB)";
		case N64SaveType::Sram128K: return "SRAM (128 KB)";
		case N64SaveType::FlashRam: return "FlashRAM";
		default: return "none";
	}
}

void N64Console::LogRomInfo(VirtualFile& romFile, const N64RomInfo& info)
{
	MessageManager::Log("-----------------------------");
	MessageManager::Log("File: " + romFile.GetFileName());
	MessageManager::Log("Title: " + info.Title);
	if(!info.GameCode.empty()) {
		MessageManager::Log("Product number: " + info.GameCode + " (version 1." + std::to_string(info.Revision) + ")");
	}
	MessageManager::Log(string("Region: ") + (info.IsRegionFree ? "all" : (info.IsPal ? "PAL" : "NTSC")));
	MessageManager::Log("Security chip: " + info.SecurityChip);
	MessageManager::Log(string("Save: ") + GetSaveTypeName(info.SaveType) + (info.IsKnownGame ? "" : " (the game isn't in the list: its type can be selected in the settings)"));
	if(info.UsesControllerPak || info.UsesRumblePak) {
		MessageManager::Log(string("Accessories: ") + (info.UsesControllerPak ? "Controller Pak" : "") + (info.UsesControllerPak && info.UsesRumblePak ? ", " : "") + (info.UsesRumblePak ? "Rumble Pak" : ""));
	}
	MessageManager::Log("-----------------------------");
}

//---- Saves. The files are the same as those of other emulators and cartridges for SD cards: only the contents, without a header ----

static const char* GetSaveExtension(N64SaveType type)
{
	switch(type) {
		case N64SaveType::Eeprom4K:
		case N64SaveType::Eeprom16K: return ".eep";
		case N64SaveType::FlashRam: return ".fla";
		default: return ".sra";
	}
}

static string GetPakExtension(int port)
{
	return "_" + std::to_string(port + 1) + ".mpk";
}

void N64Console::LoadBattery()
{
	BatteryManager* batteryManager = _emu->GetBatteryManager();
	if(_core->GetSaveType() != N64SaveType::None) {
		vector<uint8_t> data = batteryManager->LoadBattery(GetSaveExtension(_core->GetSaveType()));
		if(!data.empty()) {
			_core->SetSaveData(data);
		}
	}
	if(_core->GetRomInfo().HasClock) {
		_core->SetClockData(batteryManager->LoadBattery(".rtc"));
	}
	_savedData = _core->GetSaveData();
	_lastData = _savedData;
}

//The Controller Pak was just plugged in
void N64Console::LoadControllerPak(int port)
{
	_savedPaks[port] = _core->GetControllerPak(port);
	if(!_savedPaks[port].empty()) {
		vector<uint8_t> data = _emu->GetBatteryManager()->LoadBattery(_saveName + GetPakExtension(port));
		if(data.size() == _savedPaks[port].size()) {
			_core->SetControllerPak(port, data);
			_savedPaks[port] = data;
		}
	}
}

//Write the files soon after the game has saved, instead of only when the game is closed
void N64Console::CheckSaveData()
{
	if(_frameCount % 30 == 0) {
		vector<uint8_t> data = _core->GetSaveData();
		for(int i = 0; i < N64Input::DeviceCount; i++) {
			vector<uint8_t> pak = _core->GetControllerPak(i);
			data.insert(data.end(), pak.begin(), pak.end());
		}
		if(data != _lastData) {
			_lastData = data;
			_saveDelay = 2;
		} else if(_saveDelay > 0 && --_saveDelay == 0) {
			SaveBattery();
		}
	}
}

void N64Console::SaveBattery()
{
	if(!_core) {
		return;
	}

	//Don't create files for games that don't save anything
	BatteryManager* batteryManager = _emu->GetBatteryManager();
	vector<uint8_t> data = _core->GetSaveData();
	if(!data.empty() && data != _savedData) {
		batteryManager->SaveBattery(GetSaveExtension(_core->GetSaveType()), data.data(), (uint32_t)data.size());
		_savedData = data;
	}
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		vector<uint8_t> pak = _core->GetControllerPak(i);
		if(!pak.empty() && pak != _savedPaks[i]) {
			batteryManager->SaveBattery(_saveName + GetPakExtension(i), pak.data(), (uint32_t)pak.size());
			_savedPaks[i] = pak;
		}
	}
	if(_core->GetRomInfo().HasClock) {
		vector<uint8_t> clock = _core->GetClockData();
		batteryManager->SaveBattery(".rtc", clock.data(), (uint32_t)clock.size());
	}
}

MemoryType N64Console::GetMemoryType(N64MemoryId id)
{
	switch(id) {
		case N64MemoryId::WorkRam: return MemoryType::N64WorkRam;
		case N64MemoryId::RspDmem: return MemoryType::N64RspDmem;
		case N64MemoryId::RspImem: return MemoryType::N64RspImem;
		case N64MemoryId::PrgRom: return MemoryType::N64PrgRom;
		case N64MemoryId::SaveRam: return MemoryType::N64SaveRam;
		case N64MemoryId::ControllerPak1: return MemoryType::N64ControllerPak1;
		case N64MemoryId::ControllerPak2: return MemoryType::N64ControllerPak2;
		case N64MemoryId::ControllerPak3: return MemoryType::N64ControllerPak3;
		case N64MemoryId::ControllerPak4: return MemoryType::N64ControllerPak4;
		case N64MemoryId::PifRam: return MemoryType::N64PifRam;
		default: return MemoryType::None;
	}
}

N64MemoryId N64Console::GetMemoryId(MemoryType type)
{
	switch(type) {
		case MemoryType::N64WorkRam: return N64MemoryId::WorkRam;
		case MemoryType::N64RspDmem: return N64MemoryId::RspDmem;
		case MemoryType::N64RspImem: return N64MemoryId::RspImem;
		case MemoryType::N64PrgRom: return N64MemoryId::PrgRom;
		case MemoryType::N64SaveRam: return N64MemoryId::SaveRam;
		case MemoryType::N64ControllerPak1: return N64MemoryId::ControllerPak1;
		case MemoryType::N64ControllerPak2: return N64MemoryId::ControllerPak2;
		case MemoryType::N64ControllerPak3: return N64MemoryId::ControllerPak3;
		case MemoryType::N64ControllerPak4: return N64MemoryId::ControllerPak4;
		case MemoryType::N64PifRam: return N64MemoryId::PifRam;
		default: return N64MemoryId::None;
	}
}

void N64Console::RegisterMemory()
{
	for(int i = 1; i < (int)N64MemoryId::Count; i++) {
		uint32_t size = 0;
		uint8_t* memory = _core->GetMemory((N64MemoryId)i, size);
		_emu->RegisterMemory(GetMemoryType((N64MemoryId)i), memory && size > 0 ? memory : nullptr, memory ? size : 0);
	}
}

void N64Console::ProcessMemoryMoved()
{
	if(_core) {
		RegisterMemory();
		for(int i = 0; i < N64Input::DeviceCount; i++) {
			uint32_t size = 0;
			_core->GetMemory((N64MemoryId)((int)N64MemoryId::ControllerPak1 + i), size);
			if(size > 0 && _savedPaks[i].empty()) {
				LoadControllerPak(i);
			} else if(size == 0) {
				_savedPaks[i].clear();
			}
		}
	}
}

void N64Console::Reset()
{
	_core->Reset();
}

N64VideoSettings N64Console::GetVideoSettings()
{
	N64Config& cfg = _emu->GetSettings()->GetN64Config();
	N64VideoSettings settings;
	settings.Scale = (uint8_t)cfg.Resolution;
	settings.Supersampling = cfg.Supersampling;
	settings.VideoInterfaceFilters = cfg.VideoFilters;
	settings.WeaveDeinterlacing = cfg.DeinterlaceMode == N64ConfigDeinterlaceMode::Weave;
	return settings;
}

void N64Console::UpdateVibration(const N64Frame& frame)
{
	bool vibration = false;
	if(_emu->GetSettings()->GetN64Config().Vibration) {
		for(bool rumble : frame.Rumble) {
			vibration |= rumble;
		}
	}
	if(vibration != _vibration) {
		_vibration = vibration;
		KeyManager::SetForceFeedback(vibration ? 0xFFFF : 0);
	}
}

void N64Console::RunFrame()
{
	_core->SetVideoSettings(GetVideoSettings());
	UpdateHooks();
	StartRewindSegment();
	_emu->ProcessEvent(EventType::StartFrame, CpuType::N64);

	N64Input input;
	_controlManager->GetInput(input, _core->GetRomInfo());
	_controlManager->SetInputReadFlag();

	N64Frame frame;
	if(_core->RunFrame(input, frame)) {
		for(const N64AudioBlock& block : frame.Audio) {
			if(block.Count > 0) {
				_emu->GetSoundMixer()->PlayAudioBuffer((int16_t*)block.Samples, block.Count, block.Rate);
			}
		}
		UpdateFrameBuffer(frame);
		UpdateVibration(frame);
	} else {
		//Another Nintendo 64 game (e.g. the history viewer's) is stopped in the debugger
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(10));
	}
	CheckSaveData();

	_emu->ProcessEvent(EventType::EndFrame, CpuType::N64);
	_frameCount++;
	_emu->GetNotificationManager()->SendNotification(ConsoleNotificationType::PpuFrameDone);

	RenderedFrame renderedFrame(_frameBuffers[_currentBuffer].data(), _frameSize.Width, _frameSize.Height, 320.0 / _frameSize.Width, _frameCount, _controlManager->GetPortStates());
	bool rewinding = _emu->GetRewindManager()->IsRewinding();
	_emu->GetVideoDecoder()->UpdateFrame(renderedFrame, rewinding, rewinding);

	ProcessDebuggerEndOfFrame();

	_emu->ProcessEndOfFrame();
	_controlManager->UpdateControlDevices();
	_controlManager->UpdateInputState();
}

void N64Console::UpdateFrameBuffer(const N64Frame& frame)
{
	//The lines always have 640 pixels (or 2, 4, 8 times as many), and there are 240 or 480 of them (PAL: 288 or 576)
	constexpr uint32_t lineWidth = 640;
	const bool hasPicture = frame.Pixels && frame.Width >= lineWidth;
	const uint32_t scale = hasPicture ? frame.Width / lineWidth : 1;
	const uint32_t width = lineWidth * scale;
	const uint32_t height = (_core->IsPal() ? 576 : 480) * scale;

	_currentBuffer ^= 1;
	vector<uint32_t>& buffer = _frameBuffers[_currentBuffer];
	buffer.resize(width * height);
	_frameSize = { width, height };

	if(!hasPicture) {
		std::fill(buffer.begin(), buffer.end(), 0);
		return;
	}

	const uint32_t repeatLines = frame.Height * 2 <= height ? 2 : 1;
	const uint32_t lineCount = std::min(frame.Height * repeatLines, height);
	for(uint32_t y = 0; y < lineCount; y++) {
		memcpy(buffer.data() + y * width, frame.Pixels + (y / repeatLines) * frame.Pitch, width * sizeof(uint32_t));
	}
	std::fill(buffer.begin() + lineCount * width, buffer.end(), 0);
}

void N64Console::UpdateCheats()
{
	vector<N64Core::Cheat> cheats;
	for(CheatCode& cheat : _emu->GetCheatManager()->GetCheats()) {
		string code = cheat.Code;
		if(cheat.Type == CheatType::N64GameShark && code.size() == 12) {
			cheats.push_back({ (uint32_t)HexUtilities::FromHex(code.substr(0, 8)), (uint16_t)HexUtilities::FromHex(code.substr(8, 4)) });
		}
	}
	_core->SetCheats(cheats);
}

void N64Console::ProcessNotification(ConsoleNotificationType type, void* parameter)
{
	if(type == ConsoleNotificationType::CheatsChanged && _core) {
		UpdateCheats();
	}
}

BaseControlManager* N64Console::GetControlManager()
{
	return _controlManager.get();
}

ConsoleRegion N64Console::GetRegion()
{
	if(_core->IsPal()) {
		return ConsoleRegion::Pal;
	}
	const string& code = _core->GetRomInfo().GameCode;
	return !code.empty() && code.back() == 'J' ? ConsoleRegion::NtscJapan : ConsoleRegion::Ntsc;
}

ConsoleType N64Console::GetConsoleType()
{
	return ConsoleType::N64;
}

vector<CpuType> N64Console::GetCpuTypes()
{
	return { CpuType::N64, CpuType::N64Rsp };
}

RomFormat N64Console::GetRomFormat()
{
	return RomFormat::N64;
}

double N64Console::GetFps()
{
	return _core->GetFps();
}

BaseVideoFilter* N64Console::GetVideoFilter(bool getDefaultFilter)
{
	return new N64DefaultVideoFilter(_emu);
}

PpuFrameInfo N64Console::GetPpuFrame()
{
	PpuFrameInfo frame = {};
	frame.FirstScanline = 0;
	frame.FrameCount = _frameCount;
	frame.Width = _frameSize.Width;
	frame.Height = _frameSize.Height;
	frame.ScanlineCount = _core->IsPal() ? 313 : 263;
	frame.CycleCount = _core->IsPal() ? 11999 : 11917;
	frame.FrameBufferSize = frame.Width * frame.Height * sizeof(uint32_t);
	frame.FrameBuffer = (uint8_t*)_frameBuffers[_currentBuffer].data();
	return frame;
}

uint32_t N64Console::GetFrameCount()
{
	return _frameCount;
}

string N64Console::GetHash(HashType hashType)
{
	uint32_t size = 0;
	_core->GetMemory(N64MemoryId::PrgRom, size);
	vector<uint8_t> rom(size);
	if(size > 0) {
		_core->ReadMemory(N64MemoryId::PrgRom, 0, size, rom.data());
	}
	return hashType == HashType::Sha1 ? SHA1::GetHash(rom) : "";
}

uint64_t N64Console::GetMasterClock()
{
	return _core->GetClock();
}

uint32_t N64Console::GetMasterClockRate()
{
	return N64Core::ClockRate;
}

AudioTrackInfo N64Console::GetAudioTrackInfo()
{
	return {};
}

void N64Console::ProcessAudioPlayerAction(AudioPlayerActionParams p)
{
}

N64Debugger* N64Console::GetDebugger(CpuType type)
{
	return (N64Debugger*)_emu->InternalGetDebugger()->GetCpuDebugger(type);
}

void N64Console::ProcessDebuggerEndOfFrame()
{
	if(_emu->InternalGetDebugger()) {
		//The debugger's windows can always stop the console here, also when the debugger isn't called for each instruction
		UpdateInstruction(CpuType::N64);
		UpdateInstruction(CpuType::N64Rsp);
		GetDebugger(CpuType::N64)->ProcessEndOfFrame(_hooks.Instructions);
		GetDebugger(CpuType::N64Rsp)->ProcessEndOfFrame(_hooks.RspInstructions);
	}
}

bool N64Console::NeedInstructionHooks(CpuType type)
{
	//Games are slower when the debugger is called before each instruction: only do it for the tools that need it
	Debugger* debugger = _emu->InternalGetDebugger();
	EmuSettings* settings = _emu->GetSettings();
	const DebuggerFlags windowFlag = type == CpuType::N64Rsp ? DebuggerFlags::N64RspDebuggerEnabled : DebuggerFlags::N64DebuggerEnabled;
	return settings->CheckDebuggerFlag(windowFlag) || settings->CheckDebuggerFlag(DebuggerFlags::ProcessorToolsEnabled) || debugger->GetTraceLogger(type)->IsEnabled() || debugger->GetCpuDebugger(type)->IsStepBackRequested() || debugger->GetScriptManager()->HasCpuMemoryCallbacks();
}

void N64Console::UpdateHooks()
{
	N64Core::Hooks hooks;
	if(_emu->InternalGetDebugger()) {
		hooks.Instructions = NeedInstructionHooks(CpuType::N64);
		hooks.RspInstructions = NeedInstructionHooks(CpuType::N64Rsp);
		hooks.Accesses = hooks.Instructions && GetDebugger(CpuType::N64)->NeedAccesses();
		hooks.RspAccesses = hooks.RspInstructions && GetDebugger(CpuType::N64Rsp)->NeedAccesses();
	}
	_hooks = hooks;
	_core->SetHooks(hooks);
}

//The time of the recompilers is a little different from the one of the debugger. A step back that started at a state from before the
//debugger's window was opened would find another moment of the game.
void N64Console::StartRewindSegment()
{
	const bool isChanged = _hooks.Instructions != _previousHooks.Instructions || _hooks.RspInstructions != _previousHooks.RspInstructions;
	_previousHooks = _hooks;
	Debugger* debugger = _emu->InternalGetDebugger();
	if(isChanged && !_emu->IsRunAheadFrame() && !(debugger && debugger->GetCpuDebugger(CpuType::N64)->IsStepBackRequested())) {
		_emu->GetRewindManager()->StartNewSegment();
	}
}

//Both windows can be used while one of the processors is stopped
void N64Console::ProcessDebuggerChanges()
{
	GetDebugger(CpuType::N64)->ProcessChanges();
	GetDebugger(CpuType::N64Rsp)->ProcessChanges();
}

void N64Console::UpdateInstruction(CpuType type)
{
	if(type == CpuType::N64Rsp) {
		const N64RspRegisters regs = _core->GetRspRegisters();
		_instructions[1] = { regs.PC, regs.OpCode };
	} else {
		const N64Registers regs = _core->GetRegisters();
		_instructions[0] = { DebugUtilities::GetN64PhysicalPosition(regs.PhysicalPC), regs.OpCode };
	}
}

void N64Console::SetProgramCounter(uint32_t position, CpuType type)
{
	if(type == CpuType::N64Rsp) {
		_core->SetRspProgramCounter(position);
	} else {
		_core->SetProgramCounter(DebugUtilities::GetN64Address(position) & 0x1FFFFFFF);
	}
}

uint32_t N64Console::GetPosition(uint64_t address)
{
	return DebugUtilities::GetN64PhysicalPosition(_core->GetPhysicalAddress(address));
}

N64CpuState N64Console::GetCpuState()
{
	const N64Registers regs = _core->GetRegisters();
	N64CpuState state = {};
	state.CycleCount = _core->GetClock();
	memcpy(state.R, regs.R, sizeof(state.R));
	state.HI = regs.HI;
	state.LO = regs.LO;
	state.PC = regs.PC;
	memcpy(state.Cop0, regs.Cop0, sizeof(state.Cop0));
	memcpy(state.F, regs.F, sizeof(state.F));
	state.FpuControl = regs.FpuControl;
	state.LoadLinked = regs.LoadLinked;
	state.IsDelaySlot = regs.IsDelaySlot;
	return state;
}

void N64Console::SetCpuState(const N64CpuState& state)
{
	N64Registers regs = _core->GetRegisters();
	const uint64_t pc = regs.PC;
	memcpy(regs.R, state.R, sizeof(regs.R));
	regs.HI = state.HI;
	regs.LO = state.LO;
	memcpy(regs.Cop0, state.Cop0, sizeof(regs.Cop0));
	memcpy(regs.F, state.F, sizeof(regs.F));
	regs.FpuControl = state.FpuControl;
	_core->SetRegisters(regs);
	const uint32_t address = _core->GetPhysicalAddress(state.PC);
	if(state.PC != pc && address != 0xFFFFFFFF) {
		_core->SetProgramCounter(address);
	}
	UpdateInstruction(CpuType::N64);
}

N64RspState N64Console::GetRspState()
{
	const N64RspRegisters regs = _core->GetRspRegisters();
	N64RspState state = {};
	state.CycleCount = _core->GetClock();
	memcpy(state.R, regs.R, sizeof(state.R));
	state.PC = regs.PC;
	memcpy(state.V, regs.V, sizeof(state.V));
	memcpy(state.Accumulator, regs.Accumulator, sizeof(state.Accumulator));
	state.VCO = regs.VCO;
	state.VCC = regs.VCC;
	state.VCE = regs.VCE;
	state.Status = regs.Status;
	state.DmaMemoryAddress = regs.DmaMemoryAddress;
	state.DmaRamAddress = regs.DmaRamAddress;
	state.IsDelaySlot = regs.IsDelaySlot;
	state.Halted = regs.Halted;
	return state;
}

void N64Console::SetRspState(const N64RspState& state)
{
	N64RspRegisters regs = _core->GetRspRegisters();
	const uint32_t pc = regs.PC;
	memcpy(regs.R, state.R, sizeof(regs.R));
	memcpy(regs.V, state.V, sizeof(regs.V));
	memcpy(regs.Accumulator, state.Accumulator, sizeof(regs.Accumulator));
	regs.VCO = state.VCO;
	regs.VCC = state.VCC;
	regs.VCE = state.VCE;
	_core->SetRspRegisters(regs);
	if(state.PC != pc) {
		_core->SetRspProgramCounter(state.PC);
	}
	UpdateInstruction(CpuType::N64Rsp);
}

AddressInfo N64Console::GetAbsoluteAddress(uint32_t relAddress, CpuType cpuType)
{
	auto get = [](uint32_t offset, MemoryType type) -> AddressInfo { return { (int32_t)offset, type }; };

	if(cpuType == CpuType::N64Rsp) {
		if(relAddress < DebugUtilities::N64RspMemorySize) {
			return get(relAddress & 0xFFF, relAddress < 0x1000 ? MemoryType::N64RspDmem : MemoryType::N64RspImem);
		}
	} else if(relAddress < DebugUtilities::N64RspPosition) {
		return get(relAddress, MemoryType::N64WorkRam);
	} else if(relAddress < DebugUtilities::N64RspPosition + DebugUtilities::N64RspMemorySize) {
		return GetAbsoluteAddress(relAddress - DebugUtilities::N64RspPosition, CpuType::N64Rsp);
	} else if(relAddress >= DebugUtilities::N64PifPosition + 0x7C0 && relAddress < DebugUtilities::N64PifPosition + 0x800) {
		return get(relAddress - DebugUtilities::N64PifPosition - 0x7C0, MemoryType::N64PifRam);
	} else if(relAddress >= DebugUtilities::N64SavePosition && relAddress < DebugUtilities::N64SavePosition + 0x20000) {
		return get(relAddress - DebugUtilities::N64SavePosition, MemoryType::N64SaveRam);
	} else if(relAddress >= DebugUtilities::N64RomPosition && relAddress < DebugUtilities::N64MemorySize) {
		return get(relAddress - DebugUtilities::N64RomPosition, MemoryType::N64PrgRom);
	}
	return { -1, MemoryType::None };
}

AddressInfo N64Console::GetAbsoluteAddress(AddressInfo& relAddress)
{
	AddressInfo address = GetAbsoluteAddress((uint32_t)relAddress.Address, relAddress.Type == MemoryType::N64RspMemory ? CpuType::N64Rsp : CpuType::N64);
	if(address.Address >= 0 && (uint32_t)address.Address >= _emu->GetMemory(address.Type).Size) {
		return { -1, MemoryType::None };
	}
	return address;
}

AddressInfo N64Console::GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType)
{
	auto get = [&](uint32_t position) -> AddressInfo { return { absAddress.Address + (int32_t)position, DebugUtilities::GetCpuMemoryType(cpuType) }; };

	if(cpuType == CpuType::N64Rsp) {
		switch(absAddress.Type) {
			case MemoryType::N64RspDmem: return get(0);
			case MemoryType::N64RspImem: return get(0x1000);
			default: return { -1, MemoryType::None };
		}
	}
	switch(absAddress.Type) {
		case MemoryType::N64WorkRam: return get(0);
		case MemoryType::N64RspDmem: return get(DebugUtilities::N64RspPosition);
		case MemoryType::N64RspImem: return get(DebugUtilities::N64RspPosition + 0x1000);
		case MemoryType::N64PifRam: return get(DebugUtilities::N64PifPosition + 0x7C0);
		case MemoryType::N64SaveRam: return get(DebugUtilities::N64SavePosition);
		case MemoryType::N64PrgRom: return get(DebugUtilities::N64RomPosition);
		default: return { -1, MemoryType::None };
	}
}

uint8_t N64Console::DebugRead(uint32_t addr, CpuType cpuType)
{
	AddressInfo target = GetAbsoluteAddress(addr, cpuType);
	return target.Address >= 0 ? ReadMemory(target.Type, target.Address) : 0;
}

//A big part of the processor's memory at once
void N64Console::DebugRead(uint32_t addr, uint32_t count, uint8_t* out, CpuType cpuType)
{
	memset(out, 0, count);
	const MemoryType cpuMemory = DebugUtilities::GetCpuMemoryType(cpuType);
	for(MemoryType type : { MemoryType::N64WorkRam, MemoryType::N64RspDmem, MemoryType::N64RspImem, MemoryType::N64PifRam, MemoryType::N64SaveRam, MemoryType::N64PrgRom }) {
		AddressInfo memoryStart = { 0, type };
		const AddressInfo start = GetRelativeAddress(memoryStart, cpuType);
		const uint32_t size = _emu->GetMemory(type).Size;
		if(start.Type == cpuMemory && size > 0) {
			const uint32_t first = std::max<uint32_t>(addr, start.Address);
			const uint32_t end = std::min<uint32_t>(addr + count, start.Address + size);
			if(first < end) {
				ReadMemory(type, first - start.Address, end - first, out + (first - addr));
			}
		}
	}
}

void N64Console::DebugWrite(uint32_t addr, uint8_t value, CpuType cpuType)
{
	AddressInfo target = GetAbsoluteAddress(addr, cpuType);
	if(target.Address >= 0) {
		WriteMemory(target.Type, target.Address, value);
	}
}

uint8_t N64Console::ReadMemory(MemoryType type, uint32_t offset)
{
	return _core->ReadMemory(GetMemoryId(type), offset);
}

void N64Console::ReadMemory(MemoryType type, uint32_t offset, uint32_t count, uint8_t* out)
{
	_core->ReadMemory(GetMemoryId(type), offset, count, out);
}

void N64Console::WriteMemory(MemoryType type, uint32_t offset, uint8_t value)
{
	_core->WriteMemory(GetMemoryId(type), offset, value);
}

N64PpuState N64Console::GetPpuState()
{
	N64PpuState state = {};
	state.FrameCount = _frameCount;
	_core->GetScreenPosition(state.Scanline, state.Cycle);
	return state;
}

N64State N64Console::GetState()
{
	N64State state = {};
	state.Cpu = GetCpuState();
	state.Rsp = GetRspState();
	state.Ppu = GetPpuState();
	return state;
}

void N64Console::GetConsoleState(BaseState& state, ConsoleType consoleType)
{
	(N64State&)state = GetState();
}

void N64Console::ProcessLogMessage(bool isError, const char* message)
{
	if(isError) {
		MessageManager::DisplayMessage("Nintendo 64", message);
	} else {
		MessageManager::Log(string("[Nintendo 64] ") + message);
	}
}

//---- Debugger: called by the engine ----

template<CpuType type>
uint8_t N64Console::ProcessInstruction(const N64Instruction& instruction)
{
	_instructionNeeds = N64InstructionNeeds::SeeAgain | N64InstructionNeeds::SeeNext;
	_instructions[type == CpuType::N64Rsp ? 1 : 0] = instruction;
	_emu->ProcessInstruction<type>();
	return _instructionNeeds;
}

uint8_t N64Console::ProcessInstruction(uint32_t address, uint32_t opCode)
{
	return ProcessInstruction<CpuType::N64>({ DebugUtilities::GetN64PhysicalPosition(address), opCode });
}

uint8_t N64Console::ProcessRspInstruction(uint32_t address, uint32_t opCode)
{
	return ProcessInstruction<CpuType::N64Rsp>({ address, opCode });
}

void N64Console::ProcessInterrupt(uint32_t returnAddress, uint32_t address, bool isInterrupt)
{
	_emu->ProcessInterrupt<CpuType::N64>(DebugUtilities::GetN64PhysicalPosition(returnAddress), DebugUtilities::GetN64PhysicalPosition(address), false);
}

template<CpuType type>
void N64Console::ProcessRead(uint32_t position, uint32_t& value, uint8_t size, bool isDma)
{
	const MemoryOperationType opType = isDma ? MemoryOperationType::DmaRead : MemoryOperationType::Read;
	switch(size) {
		case 1: _emu->ProcessMemoryRead<type, 1>(position, value, opType); break;
		case 2: _emu->ProcessMemoryRead<type, 2>(position, value, opType); break;
		case 4: _emu->ProcessMemoryRead<type, 4>(position, value, opType); break;
	}
}

template<CpuType type>
void N64Console::ProcessWrite(uint32_t position, uint32_t& value, uint8_t size, bool isDma)
{
	const MemoryOperationType opType = isDma ? MemoryOperationType::DmaWrite : MemoryOperationType::Write;
	switch(size) {
		case 1: _emu->ProcessMemoryWrite<type, 1>(position, value, opType); break;
		case 2: _emu->ProcessMemoryWrite<type, 2>(position, value, opType); break;
		case 4: _emu->ProcessMemoryWrite<type, 4>(position, value, opType); break;
	}
}

void N64Console::ProcessRead(uint32_t address, uint32_t& value, uint8_t size, bool isDma)
{
	const uint32_t position = DebugUtilities::GetN64PhysicalPosition(address);
	if(position < DebugUtilities::N64MemorySize) {
		ProcessRead<CpuType::N64>(position, value, size, isDma);
	}
}

void N64Console::ProcessWrite(uint32_t address, uint32_t& value, uint8_t size, bool isDma)
{
	const uint32_t position = DebugUtilities::GetN64PhysicalPosition(address);
	if(position < DebugUtilities::N64MemorySize) {
		ProcessWrite<CpuType::N64>(position, value, size, isDma);
	}
}

void N64Console::ProcessRspRead(uint32_t address, uint32_t value, uint8_t size, bool isDma)
{
	ProcessRead<CpuType::N64Rsp>(address, value, size, isDma);
}

void N64Console::ProcessRspWrite(uint32_t address, uint32_t value, uint8_t size, bool isDma)
{
	ProcessWrite<CpuType::N64Rsp>(address, value, size, isDma);
}

void N64Console::Serialize(Serializer& s)
{
	SV(_controlManager);
	SV(_frameCount);

	if(s.GetFormat() == SerializeFormat::Map) {
		//Used by Lua scripts: only the processors' registers and the position on the screen
		N64State state = GetState();
		SVArray(state.Cpu.R, 32);
		SV(state.Cpu.PC);
		SV(state.Cpu.HI);
		SV(state.Cpu.LO);
		SVArray(state.Cpu.Cop0, 32);
		SVArray(state.Cpu.F, 32);
		SV(state.Cpu.FpuControl);
		SVArray(state.Rsp.R, 32);
		SV(state.Rsp.PC);
		SV(state.Rsp.Status);
		SV(state.Ppu.Scanline);
		SV(state.Ppu.Cycle);
		return;
	}

	if(s.IsSaving()) {
		s.WriteArray("stateData.data()", [&](vector<uint8_t>& out) { _core->SaveState(out); });
	} else {
		uint32_t stateSize = 0;
		uint8_t* stateData = s.ReadArray("stateData.data()", stateSize);
		if(!stateData || !_core->LoadState(stateData, stateSize)) {
			s.SetErrorFlag();
		}

		if(_emu->InternalGetDebugger()) {
			GetDebugger(CpuType::N64)->UpdatePreviousInstruction();
			GetDebugger(CpuType::N64Rsp)->UpdatePreviousInstruction();
		}
	}
}
