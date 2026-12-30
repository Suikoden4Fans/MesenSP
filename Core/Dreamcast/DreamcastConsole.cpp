#include "pch.h"
#include <chrono>
#include <ctime>
#include <thread>
#include "Dreamcast/DreamcastConsole.h"
#include "Dreamcast/DreamcastControlManager.h"
#include "Dreamcast/DreamcastDefaultVideoFilter.h"
#include "Dreamcast/Debugger/DreamcastDebugger.h"
#include "Debugger/Debugger.h"
#include "Shared/BatteryManager.h"
#include "Shared/CheatManager.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/EventType.h"
#include "Shared/FirmwareHelper.h"
#include "Shared/KeyManager.h"
#include "Shared/MemoryOperationType.h"
#include "Shared/MemoryType.h"
#include "Shared/MessageManager.h"
#include "Shared/NotificationManager.h"
#include "Shared/RenderedFrame.h"
#include "Shared/RewindManager.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Video/VideoDecoder.h"
#include "Utilities/DiscList.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/Serializer.h"
#include "Utilities/sha1.h"
#include "Utilities/VirtualFile.h"

DreamcastConsole::DreamcastConsole(Emulator* emu)
{
	_emu = emu;
	_emptyFrame.resize(640 * 480);
	_frame.Pixels = _emptyFrame.data();
}

DreamcastConsole::~DreamcastConsole()
{
	if(_vibration) {
		KeyManager::SetForceFeedback(0);
	}
}

//The console's settings
static constexpr const char* FlashExtension = ".dcflash";

//The card in the first slot of a controller: A1, B1, C1 or D1, like in the console's own menu
static string GetMemoryCardExtension(int port)
{
	return string(".") + (char)('A' + port) + "1.vmu";
}

LoadRomResult DreamcastConsole::LoadRom(VirtualFile& romFile)
{
	string ext = romFile.GetFileExtension();
	bool isShared = ext == ".cue" || ext == ".chd" || ext == ".m3u"; //Discs of other consoles have the same types of files
	if(romFile.IsArchive()) {
		if(!isShared && ext != ".elf") {
			MessageManager::DisplayMessage("Error", "Discs can't be opened from an archive: extract all the files first.");
			return LoadRomResult::Failure;
		}
		return LoadRomResult::UnknownType;
	}

	_romPath = romFile.GetFilePath();
	DreamcastSettings settings;
	settings.DiscPath = _romPath;

	DreamcastDiscInfo info;
	if(ext == ".elf") {
		//Programs made by users: 32 bits, little endian, SH processor
		vector<uint8_t>& data = romFile.GetData();
		if(data.size() < 0x34 || data[4] != 1 || data[5] != 1 || data[0x12] != 0x2A) {
			return LoadRomResult::UnknownType;
		}
	} else {
		bool isDreamcastDisc = false;
		if(!DreamcastCore::ReadDiscInfo(settings.DiscPath, isDreamcastDisc, info) || !isDreamcastDisc) {
			if(isShared) {
				return LoadRomResult::UnknownType;
			}
			MessageManager::DisplayMessage("Error", "This file isn't a Dreamcast disc: " + romFile.GetFileName());
			return LoadRomResult::Failure;
		}
	}

	LogDiscInfo(romFile, info);
	if(!InitSettings(settings)) {
		return LoadRomResult::Failure;
	}

	vector<string> discs = GetDiscList();
	if(ext != ".m3u" && !discs.empty() && discs[0] != _romPath) {
		_saveName = FolderUtilities::GetFilename(discs[0], false);
	}
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		_savedMemoryCards[i] = _emu->GetBatteryManager()->LoadBattery(_saveName + GetMemoryCardExtension(i));
		settings.MemoryCards[i] = _savedMemoryCards[i];
	}
	settings.Flash = _emu->GetBatteryManager()->LoadBattery(_saveName + FlashExtension);

	_core = DreamcastCore::Create(this, settings);
	if(!_core) {
		return LoadRomResult::Failure;
	}
	string graphicsCard = DreamcastCore::GetGraphicsCard();
	if(graphicsCard.empty()) {
		MessageManager::DisplayMessage("Error", "The Dreamcast needs a graphics card with DirectX 11: there won't be any picture.");
	} else {
		MessageManager::Log("Graphics card: " + graphicsCard);
	}

	//The engine writes the language, the date, etc.: only what the game changes after this must be saved
	_savedFlash = _core->GetFlash();

	UpdateCurrentDisc();
	RegisterMemory();
	_controlManager.reset(new DreamcastControlManager(_emu));
	UpdateCheats();
	return LoadRomResult::Success;
}

void DreamcastConsole::LogDiscInfo(VirtualFile& romFile, const DreamcastDiscInfo& info)
{
	MessageManager::Log("-----------------------------");
	MessageManager::Log("File: " + romFile.GetFileName());
	if(!info.ProductId.empty()) {
		MessageManager::Log("Title: " + info.Title);
		MessageManager::Log("Product number: " + info.ProductId);
		MessageManager::Log("Regions: " + info.Areas);
		if(info.DiscCount > 1) {
			MessageManager::Log("Disc: " + std::to_string(info.DiscNumber) + "/" + std::to_string(info.DiscCount));
		}
	}
	MessageManager::Log("-----------------------------");
}

bool DreamcastConsole::InitSettings(DreamcastSettings& settings)
{
	DreamcastConfig& cfg = _emu->GetSettings()->GetDreamcastConfig();
	settings.Region = (DreamcastRegion)cfg.Region;
	settings.Broadcast = (DreamcastBroadcast)cfg.TvStandard;
	settings.Language = (DreamcastLanguage)cfg.Language;
	settings.Cable = (DreamcastCable)cfg.Cable;
	settings.Bios = (DreamcastBios)cfg.Bios;
	if(settings.Bios != DreamcastBios::BuiltIn && !FirmwareHelper::FindDreamcastBios(_emu, settings.BiosPath, settings.Bios == DreamcastBios::Console)) {
		return false;
	}

	//The console's clock is set to the current date and time. Movies need to start at the same time as when they were recorded.
	std::time_t now = std::time(nullptr);
	std::tm local;
	std::tm utc;
#ifdef _WIN32
	localtime_s(&local, &now);
	gmtime_s(&utc, &now);
#else
	localtime_r(&now, &local);
	gmtime_r(&now, &utc);
#endif
	utc.tm_isdst = local.tm_isdst;
	uint32_t seconds = (uint32_t)(now + (std::mktime(&local) - std::mktime(&utc)));
	if(_emu->GetSettings()->CheckFlag(EmulationFlags::TestMode)) {
		//Recorded tests must be reproducible
		seconds = settings.Time;
	}

	vector<uint8_t> time;
	for(int i = 0; i < 4; i++) {
		time.push_back((uint8_t)(seconds >> (i * 8)));
	}
	time = _emu->GetBatteryManager()->GetStartData(".rtc", time);
	if(time.size() >= 4) {
		settings.Time = time[0] | (time[1] << 8) | (time[2] << 16) | ((uint32_t)time[3] << 24);
	}
	return true;
}

DreamcastVideoSettings DreamcastConsole::GetVideoSettings()
{
	DreamcastConfig& cfg = _emu->GetSettings()->GetDreamcastConfig();
	DreamcastVideoSettings settings;
	settings.Scale = (int)cfg.Resolution;
	settings.AccurateTransparency = cfg.AccurateTransparency;
	settings.AccuratePicture = cfg.AccuratePicture;
	settings.Widescreen = cfg.Widescreen;
	settings.AnisotropicFiltering = (int)cfg.AnisotropicFiltering;
	settings.TextureFiltering = (int)cfg.TextureFiltering;
	settings.ShowMemoryCardScreen = cfg.ShowMemoryCardScreen;
	return settings;
}

DreamcastSpeedSettings DreamcastConsole::GetSpeedSettings()
{
	DreamcastConfig& cfg = _emu->GetSettings()->GetDreamcastConfig();
	DreamcastSpeedSettings settings;
	settings.Processor = (int)cfg.CpuSpeed;
	settings.FastDisc = cfg.FastDisc;
	return settings;
}

MemoryType DreamcastConsole::GetMemoryType(DreamcastMemoryId id)
{
	switch(id) {
		case DreamcastMemoryId::WorkRam: return MemoryType::DreamcastWorkRam;
		case DreamcastMemoryId::VideoRam: return MemoryType::DreamcastVideoRam;
		case DreamcastMemoryId::SoundRam: return MemoryType::DreamcastSoundRam;
		case DreamcastMemoryId::Bios: return MemoryType::DreamcastBootRom;
		case DreamcastMemoryId::Flash: return MemoryType::DreamcastFlash;
		default: return MemoryType::None;
	}
}

DreamcastMemoryId DreamcastConsole::GetMemoryId(MemoryType type)
{
	switch(type) {
		case MemoryType::DreamcastWorkRam: return DreamcastMemoryId::WorkRam;
		case MemoryType::DreamcastVideoRam: return DreamcastMemoryId::VideoRam;
		case MemoryType::DreamcastSoundRam: return DreamcastMemoryId::SoundRam;
		case MemoryType::DreamcastBootRom: return DreamcastMemoryId::Bios;
		case MemoryType::DreamcastFlash: return DreamcastMemoryId::Flash;
		default: return DreamcastMemoryId::None;
	}
}

void DreamcastConsole::RegisterMemory()
{
	for(int i = 1; i < (int)DreamcastMemoryId::Count; i++) {
		DreamcastMemoryId id = (DreamcastMemoryId)i;
		uint32_t size = 0;
		uint8_t* memory = _core->GetMemory(id, size);
		if(memory && size > 0) {
			_emu->RegisterMemory(GetMemoryType(id), memory, size);
		}
	}
}

void DreamcastConsole::Reset()
{
	_core->Reset();
}

void DreamcastConsole::ProcessDiscChange()
{
	{
		auto lock = _discLock.AcquireSafe();
		if(_hasDiscRequest) {
			_hasDiscRequest = false;
			_core->SetDisc("");
			_nextDisc = _requestedDisc;
			_openDriveCounter = OpenDriveFrames;
			_currentDisc = _nextDisc;
		}
	}

	if(_openDriveCounter > 0 && --_openDriveCounter == 0) {
		string name = FolderUtilities::GetFilename(_nextDisc, true);
		if(_core->SetDisc(_nextDisc)) {
			MessageManager::DisplayMessage("Dreamcast", "Disc in the drive: " + name);
		} else {
			MessageManager::DisplayMessage("Error", "CouldNotLoadFile", name);
		}
		_nextDisc.clear();
		UpdateCurrentDisc();
	}
}

void DreamcastConsole::UpdateCurrentDisc()
{
	auto lock = _discLock.AcquireSafe();
	_currentDisc = _openDriveCounter > 0 ? _nextDisc : _core->GetDisc();
}

void DreamcastConsole::ProcessVibration(int port, float power, uint32_t milliseconds)
{
	_vibration = (uint16_t)std::clamp(power * 65535.0f, 0.0f, 65535.0f);
	_vibrationFrames = (uint32_t)(milliseconds * GetFps() / 1000) + 1;
	KeyManager::SetForceFeedback(_vibration);
}

void DreamcastConsole::UpdateVibration()
{
	if(_vibrationFrames > 0 && --_vibrationFrames == 0 && _vibration > 0) {
		_vibration = 0;
		KeyManager::SetForceFeedback(0);
	}
}

void DreamcastConsole::RunFrame()
{
	_core->SetVideoSettings(GetVideoSettings());
	_core->SetSpeedSettings(GetSpeedSettings());
	ProcessDiscChange();
	_emu->ProcessEvent(EventType::StartFrame, CpuType::DreamcastSh4);
	UpdateHooks();

	DreamcastInput input;
	_controlManager->GetInput(input);
	_controlManager->SetInputReadFlag();

	DreamcastFrame frame;
	if(_core->RunFrame(input, frame)) {
		_emu->GetSoundMixer()->PlayAudioBuffer((int16_t*)frame.Audio, frame.AudioCount, DreamcastCore::AudioRate);
		if(frame.Pixels) {
			_frame = frame;
		}
	} else {
		//The engine is used by another Dreamcast game (e.g. the history viewer's), or it has stopped
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(10));
	}
	UpdateVibration();

	//Write the files soon after the game has saved, instead of only when the game is closed
	if(++_saveCheckCounter == 60) {
		_saveCheckCounter = 0;
		SaveBattery();
	}

	_emu->ProcessEvent(EventType::EndFrame, CpuType::DreamcastSh4);
	_frameCount++;
	_emu->GetNotificationManager()->SendNotification(ConsoleNotificationType::PpuFrameDone);

	//The size of the windows is the one of a picture with 240 lines (like most of the other consoles), whatever the resolution is
	RenderedFrame renderedFrame((void*)_frame.Pixels, _frame.Width, _frame.Height, 240.0 / _frame.Height, _frameCount, _controlManager->GetPortStates());
	bool rewinding = _emu->GetRewindManager()->IsRewinding();
	_emu->GetVideoDecoder()->UpdateFrame(renderedFrame, rewinding, rewinding);

	ProcessDebuggerEndOfFrame();

	_emu->ProcessEndOfFrame();
	_controlManager->UpdateControlDevices();
	_controlManager->UpdateInputState();
}

void DreamcastConsole::ProcessDebuggerEndOfFrame()
{
	//The debugger's windows can always stop the console here
	if(_emu->InternalGetDebugger()) {
		UpdateInstructions();
		GetDebugger(DreamcastCpuId::Main)->ProcessEndOfFrame(_hooks.Main == DreamcastHookMode::All);
		GetDebugger(DreamcastCpuId::Sound)->ProcessEndOfFrame(_hooks.Sound);
	}
}

DreamcastDebugger* DreamcastConsole::GetDebugger(DreamcastCpuId cpu)
{
	return (DreamcastDebugger*)_emu->InternalGetDebugger()->GetCpuDebugger(cpu == DreamcastCpuId::Sound ? CpuType::DreamcastArm7 : CpuType::DreamcastSh4);
}

//The engine only calls the debugger for what the windows that are open need, because it's much slower then
void DreamcastConsole::UpdateHooks()
{
	DreamcastHooks hooks;
	if(_emu->InternalGetDebugger()) {
		GetDebugger(DreamcastCpuId::Main)->GetHooks(hooks);
		GetDebugger(DreamcastCpuId::Sound)->GetHooks(hooks);
	}
	if(!(hooks == _hooks)) {
		_hooks = hooks;
		_core->SetHooks(hooks);
	}
}

//The user can ask for something else while the debugger is stopped in the middle of a frame
void DreamcastConsole::CheckHooks()
{
	if(_emu->InternalGetDebugger() && (GetDebugger(DreamcastCpuId::Main)->HasNewHooks() || GetDebugger(DreamcastCpuId::Sound)->HasNewHooks())) {
		UpdateHooks();
	}
}

//Codes have 16 digits: type and address, then the value. See CheatManager::ConvertFromDreamcastCode for the types.
void DreamcastConsole::UpdateCheats()
{
	vector<DreamcastCore::Cheat> cheats;
	for(CheatCode& cheat : _emu->GetCheatManager()->GetCheats()) {
		string code = cheat.Code;
		if(cheat.Type != CheatType::DreamcastCode || code.size() != 16) {
			continue;
		}

		uint32_t first = (uint32_t)HexUtilities::FromHex(code.substr(0, 8));
		uint32_t value = (uint32_t)HexUtilities::FromHex(code.substr(8, 8));
		uint8_t type = first >> 24;
		uint32_t address = 0x0C000000 | (first & 0xFFFFFF);
		switch(type) {
			case 0x00: cheats.push_back({ address, value & 0xFF, 1, DreamcastCore::Cheat::Condition::None }); break;
			case 0x01: cheats.push_back({ address, value & 0xFFFF, 2, DreamcastCore::Cheat::Condition::None }); break;
			case 0x02: cheats.push_back({ address, value, 4, DreamcastCore::Cheat::Condition::None }); break;

			case 0x0D: {
				//Only uses the next code when a 16-bit value is equal (0), different (1), less (2) or greater (3)
				static constexpr DreamcastCore::Cheat::Condition conditions[] = {
					DreamcastCore::Cheat::Condition::Equal, DreamcastCore::Cheat::Condition::NotEqual, DreamcastCore::Cheat::Condition::Less, DreamcastCore::Cheat::Condition::Greater
				};
				cheats.push_back({ address, value & 0xFFFF, 2, conditions[(value >> 16) & 0x03] });
				break;
			}

			default:
				if((type & 0x1C) == 0x0C) {
					//Address of the processor (8C...): the number of digits of the value isn't known, it's the size that it needs
					cheats.push_back({ address, value, (uint8_t)(value > 0xFFFF ? 4 : (value > 0xFF ? 2 : 1)), DreamcastCore::Cheat::Condition::None });
				}
				break;
		}
	}
	_core->SetCheats(cheats);
}

void DreamcastConsole::ProcessNotification(ConsoleNotificationType type, void* parameter)
{
	if(type == ConsoleNotificationType::CheatsChanged && _core) {
		UpdateCheats();
	}
}

void DreamcastConsole::SaveBattery()
{
	if(_core) {
		auto save = [this](string extension, vector<uint8_t> data, vector<uint8_t>& savedData) {
			//Don't create files for games that don't save anything
			if(!data.empty() && data != savedData) {
				_emu->GetBatteryManager()->SaveBattery(_saveName + extension, data.data(), (uint32_t)data.size());
				savedData = data;
			}
		};
		for(int i = 0; i < DreamcastInput::PortCount; i++) {
			vector<uint8_t> data = _core->GetMemoryCard(i);
			if(_savedMemoryCards[i].empty()) {
				//A new memory card: only its first contents after it was formatted by the engine
				_savedMemoryCards[i] = data;
			}
			save(GetMemoryCardExtension(i), data, _savedMemoryCards[i]);
		}
		save(FlashExtension, _core->GetFlash(), _savedFlash);
	}
}

BaseControlManager* DreamcastConsole::GetControlManager()
{
	return _controlManager.get();
}

ConsoleRegion DreamcastConsole::GetRegion()
{
	if(_core->IsPal()) {
		return ConsoleRegion::Pal;
	}
	return _core->GetDiscInfo().Areas == "J" ? ConsoleRegion::NtscJapan : ConsoleRegion::Ntsc;
}

ConsoleType DreamcastConsole::GetConsoleType()
{
	return ConsoleType::Dreamcast;
}

vector<CpuType> DreamcastConsole::GetCpuTypes()
{
	return { CpuType::DreamcastSh4, CpuType::DreamcastArm7 };
}

RomFormat DreamcastConsole::GetRomFormat()
{
	return RomFormat::Dreamcast;
}

double DreamcastConsole::GetFps()
{
	return _core->GetFps();
}

BaseVideoFilter* DreamcastConsole::GetVideoFilter(bool getDefaultFilter)
{
	return new DreamcastDefaultVideoFilter(_emu);
}

PpuFrameInfo DreamcastConsole::GetPpuFrame()
{
	//Save states contain this picture: with the high resolutions, only keep one pixel for each pixel of the console
	const uint32_t* pixels = _frame.Pixels;
	uint32_t scale = std::max(1, _frame.Height / 480);
	uint32_t width = _frame.Width / scale;
	uint32_t height = _frame.Height / scale;
	if(scale > 1) {
		_smallFrame.resize(width * height);
		for(uint32_t y = 0; y < height; y++) {
			for(uint32_t x = 0; x < width; x++) {
				_smallFrame[y * width + x] = pixels[y * scale * _frame.Width + x * scale];
			}
		}
		pixels = _smallFrame.data();
	}

	PpuFrameInfo frame = {};
	frame.FirstScanline = 0;
	frame.FrameCount = _frameCount;
	frame.Width = width;
	frame.Height = height;
	frame.ScanlineCount = _core->GetScreenPosition().LineCount;
	frame.CycleCount = 858;
	frame.FrameBufferSize = width * height * sizeof(uint32_t);
	frame.FrameBuffer = (uint8_t*)pixels;
	return frame;
}

uint32_t DreamcastConsole::GetFrameCount()
{
	return _frameCount;
}

string DreamcastConsole::GetHash(HashType hashType)
{
	//The discs are too big to read them completely: use what identifies the game
	const DreamcastDiscInfo& info = _core->GetDiscInfo();
	string text = info.ProductId + "|" + info.Areas + "|" + info.Title;
	if(info.ProductId.empty()) {
		text = FolderUtilities::GetFilename(_romPath, true);
	}
	vector<uint8_t> data(text.begin(), text.end());
	return SHA1::GetHash(data);
}

uint64_t DreamcastConsole::GetMasterClock()
{
	return _core->GetClock();
}

uint32_t DreamcastConsole::GetMasterClockRate()
{
	return DreamcastCore::ClockRate;
}

AudioTrackInfo DreamcastConsole::GetAudioTrackInfo()
{
	return {};
}

void DreamcastConsole::ProcessAudioPlayerAction(AudioPlayerActionParams p)
{
}

vector<string> DreamcastConsole::GetDiscList()
{
	return DiscList::GetDiscs(_romPath);
}

string DreamcastConsole::GetCurrentDisc()
{
	auto lock = _discLock.AcquireSafe();
	return _hasDiscRequest ? _requestedDisc : _currentDisc;
}

void DreamcastConsole::ChangeDisc(string path)
{
	auto lock = _discLock.AcquireSafe();
	_requestedDisc = path;
	_hasDiscRequest = true;
}

AddressInfo DreamcastConsole::GetAbsoluteAddress(uint32_t relAddress, CpuType cpuType)
{
	if(cpuType == CpuType::DreamcastArm7) {
		if(relAddress < 0x800000) {
			return { (int32_t)(relAddress & 0x1FFFFF), MemoryType::DreamcastSoundRam };
		}
		return { -1, MemoryType::None };
	}

	DreamcastAddress addr = DreamcastCore::GetAbsoluteAddress(relAddress);
	if(addr.Offset < 0) {
		return { -1, MemoryType::None };
	}
	return { addr.Offset, GetMemoryType(addr.Memory) };
}

AddressInfo DreamcastConsole::GetAbsoluteAddress(AddressInfo& relAddress)
{
	return GetAbsoluteAddress((uint32_t)relAddress.Address, relAddress.Type == MemoryType::DreamcastArm7Memory ? CpuType::DreamcastArm7 : CpuType::DreamcastSh4);
}

AddressInfo DreamcastConsole::GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType)
{
	if(cpuType == CpuType::DreamcastArm7) {
		if(absAddress.Type == MemoryType::DreamcastSoundRam) {
			return { absAddress.Address, MemoryType::DreamcastArm7Memory };
		}
		return { -1, MemoryType::None };
	}

	int64_t addr = DreamcastCore::GetRelativeAddress({ absAddress.Address, GetMemoryId(absAddress.Type) });
	if(addr >= 0) {
		return { (int32_t)addr, MemoryType::DreamcastSh4Memory };
	}
	return { -1, MemoryType::None };
}

uint8_t DreamcastConsole::DebugRead(uint32_t addr, CpuType cpuType)
{
	AddressInfo target = GetAbsoluteAddress(addr, cpuType);
	uint32_t size = 0;
	uint8_t* memory = target.Address >= 0 ? _core->GetMemory(GetMemoryId(target.Type), size) : nullptr;
	return memory && (uint32_t)target.Address < size ? memory[target.Address] : 0;
}

void DreamcastConsole::DebugWrite(uint32_t addr, CpuType cpuType, uint8_t value)
{
	AddressInfo target = GetAbsoluteAddress(addr, cpuType);
	if(target.Address >= 0) {
		WriteMemory(target.Type, target.Address, value);
	}
}

void DreamcastConsole::WriteMemory(MemoryType type, uint32_t offset, uint8_t value)
{
	_core->WriteMemory(GetMemoryId(type), offset, value);
}

DreamcastSh4State DreamcastConsole::GetSh4State()
{
	DreamcastSh4Registers regs = _core->GetSh4Registers();
	DreamcastSh4State state = {};
	state.CycleCount = _core->GetCycleCount(DreamcastCpuId::Main);
	memcpy(state.R, regs.R, sizeof(state.R));
	memcpy(state.Bank, regs.Bank, sizeof(state.Bank));
	state.PC = regs.PC;
	state.PR = regs.PR;
	state.GBR = regs.GBR;
	state.VBR = regs.VBR;
	state.MACH = regs.MACH;
	state.MACL = regs.MACL;
	state.SR = regs.SR;
	state.SSR = regs.SSR;
	state.SPC = regs.SPC;
	state.SGR = regs.SGR;
	state.DBR = regs.DBR;
	memcpy(state.FR, regs.FR, sizeof(state.FR));
	memcpy(state.XF, regs.XF, sizeof(state.XF));
	state.FPUL = regs.FPUL;
	state.FPSCR = regs.FPSCR;
	return state;
}

void DreamcastConsole::SetSh4State(DreamcastSh4State& state)
{
	DreamcastSh4Registers regs;
	memcpy(regs.R, state.R, sizeof(regs.R));
	memcpy(regs.Bank, state.Bank, sizeof(regs.Bank));
	regs.PR = state.PR;
	regs.GBR = state.GBR;
	regs.VBR = state.VBR;
	regs.MACH = state.MACH;
	regs.MACL = state.MACL;
	regs.SR = state.SR;
	regs.SSR = state.SSR;
	regs.SPC = state.SPC;
	regs.SGR = state.SGR;
	regs.DBR = state.DBR;
	memcpy(regs.FR, state.FR, sizeof(regs.FR));
	memcpy(regs.XF, state.XF, sizeof(regs.XF));
	regs.FPUL = state.FPUL;
	regs.FPSCR = state.FPSCR;
	_core->SetSh4Registers(regs);
	if(state.PC != _core->GetSh4Registers().PC) {
		_core->SetProgramCounter(DreamcastCpuId::Main, state.PC);
	}
	UpdateInstructions();
}

DreamcastArm7State DreamcastConsole::GetArm7State()
{
	DreamcastArm7Registers regs = _core->GetArm7Registers();
	DreamcastArm7State state = {};
	state.CycleCount = _core->GetCycleCount(DreamcastCpuId::Sound);
	memcpy(state.R, regs.R, sizeof(state.R));
	state.CPSR = regs.CPSR;
	state.SPSR = regs.SPSR;
	state.Stopped = !regs.Enabled;
	return state;
}

void DreamcastConsole::SetArm7State(DreamcastArm7State& state)
{
	DreamcastArm7Registers regs;
	memcpy(regs.R, state.R, sizeof(regs.R));
	regs.CPSR = state.CPSR;
	_core->SetArm7Registers(regs);
	_core->SetProgramCounter(DreamcastCpuId::Sound, state.R[15]);
	UpdateInstructions();
}

DreamcastPpuState DreamcastConsole::GetPpuState()
{
	DreamcastScreenPosition position = _core->GetScreenPosition();
	DreamcastPpuState state = {};
	state.FrameCount = _frameCount;
	state.Scanline = position.Line;
	state.Cycle = position.Clock * DotsPerLine / position.ClocksPerLine;
	return state;
}

void DreamcastConsole::UpdateInstructions()
{
	for(CpuType type : { CpuType::DreamcastSh4, CpuType::DreamcastArm7 }) {
		uint32_t pc = _core->GetProgramCounter(GetCpuId(type));
		uint32_t opCode = 0;
		for(int i = 0; i < (type == CpuType::DreamcastSh4 ? 2 : 4); i++) {
			opCode |= DebugRead(pc + i, type) << (i * 8);
		}
		_instructions[(int)GetCpuId(type)] = { pc, opCode };
	}
}

DreamcastState DreamcastConsole::GetState()
{
	DreamcastState state = {};
	state.Cpu = GetSh4State();
	state.SoundCpu = GetArm7State();
	state.Ppu = GetPpuState();
	return state;
}

void DreamcastConsole::GetConsoleState(BaseState& state, ConsoleType consoleType)
{
	(DreamcastState&)state = GetState();
}

void DreamcastConsole::ProcessLogMessage(bool isError, const char* message)
{
	if(isError) {
		MessageManager::DisplayMessage("Dreamcast", message);
	} else {
		MessageManager::Log(string("[Dreamcast] ") + message);
	}
}

void DreamcastConsole::ProcessInstruction(DreamcastCpuId cpu, uint32_t pc, uint32_t opCode)
{
	_instructions[(int)cpu] = { pc, opCode };
	if(cpu == DreamcastCpuId::Sound) {
		_emu->ProcessInstruction<CpuType::DreamcastArm7>();
	} else {
		_emu->ProcessInstruction<CpuType::DreamcastSh4>();
	}
	CheckHooks();
}

void DreamcastConsole::ProcessJump(uint32_t source, uint16_t opCode, uint32_t destination)
{
	if(_emu->InternalGetDebugger()) {
		GetDebugger(DreamcastCpuId::Main)->ProcessJump(source, opCode, destination);
		CheckHooks();
	}
}

bool DreamcastConsole::HasBreakRequest()
{
	Debugger* debugger = _emu->InternalGetDebugger();
	return debugger && debugger->HasBreakRequest();
}

void DreamcastConsole::ProcessInterrupt(DreamcastCpuId cpu, uint32_t returnAddress, uint32_t address)
{
	if(cpu == DreamcastCpuId::Sound) {
		_emu->ProcessInterrupt<CpuType::DreamcastArm7>(returnAddress, address, false);
	} else {
		_emu->ProcessInterrupt<CpuType::DreamcastSh4>(returnAddress, address, false);
	}
	CheckHooks();
}

template<CpuType cpuType>
static void ProcessDebuggerRead(Emulator* emu, uint32_t addr, uint32_t& value, uint8_t size)
{
	switch(size) {
		case 1: emu->ProcessMemoryRead<cpuType, 1>(addr, value, MemoryOperationType::Read); break;
		case 2: emu->ProcessMemoryRead<cpuType, 2>(addr, value, MemoryOperationType::Read); break;
		case 4: emu->ProcessMemoryRead<cpuType, 4>(addr, value, MemoryOperationType::Read); break;
	}
}

template<CpuType cpuType>
static void ProcessDebuggerWrite(Emulator* emu, uint32_t addr, uint32_t& value, uint8_t size)
{
	switch(size) {
		case 1: emu->ProcessMemoryWrite<cpuType, 1>(addr, value, MemoryOperationType::Write); break;
		case 2: emu->ProcessMemoryWrite<cpuType, 2>(addr, value, MemoryOperationType::Write); break;
		case 4: emu->ProcessMemoryWrite<cpuType, 4>(addr, value, MemoryOperationType::Write); break;
	}
}

void DreamcastConsole::ProcessRead(DreamcastCpuId cpu, uint32_t addr, uint32_t& value, uint8_t size)
{
	if(cpu == DreamcastCpuId::Sound) {
		ProcessDebuggerRead<CpuType::DreamcastArm7>(_emu, addr, value, size);
	} else {
		ProcessDebuggerRead<CpuType::DreamcastSh4>(_emu, addr, value, size);
	}
	CheckHooks();
}

void DreamcastConsole::ProcessWrite(DreamcastCpuId cpu, uint32_t addr, uint32_t& value, uint8_t size)
{
	if(cpu == DreamcastCpuId::Sound) {
		ProcessDebuggerWrite<CpuType::DreamcastArm7>(_emu, addr, value, size);
	} else {
		ProcessDebuggerWrite<CpuType::DreamcastSh4>(_emu, addr, value, size);
	}
	CheckHooks();
}

void DreamcastConsole::ProcessNewCode(uint32_t addr, uint32_t size, uint32_t fpscr)
{
	if(_emu->InternalGetDebugger()) {
		GetDebugger(DreamcastCpuId::Main)->ProcessNewCode(addr, size, fpscr);
	}
}

void DreamcastConsole::Serialize(Serializer& s)
{
	SV(_controlManager);
	SV(_frameCount);

	if(s.GetFormat() == SerializeFormat::Map) {
		//Used by scripts: the engine's data has no names, only give the processors' registers
		DreamcastState state = GetState();
		SVArray(state.Cpu.R, 16);
		SVArray(state.Cpu.Bank, 8);
		SV(state.Cpu.PC);
		SV(state.Cpu.PR);
		SV(state.Cpu.GBR);
		SV(state.Cpu.VBR);
		SV(state.Cpu.MACH);
		SV(state.Cpu.MACL);
		SV(state.Cpu.SR);
		SV(state.Cpu.SSR);
		SV(state.Cpu.SPC);
		SV(state.Cpu.SGR);
		SV(state.Cpu.DBR);
		SV(state.Cpu.FPUL);
		SV(state.Cpu.FPSCR);

		float FR[16];
		float XF[16];
		memcpy(FR, state.Cpu.FR, sizeof(FR));
		memcpy(XF, state.Cpu.XF, sizeof(XF));
		s.StreamArray(FR, 16, "state.Cpu.FR");
		s.StreamArray(XF, 16, "state.Cpu.XF");

		SVArray(state.SoundCpu.R, 16);
		SV(state.SoundCpu.CPSR);
		SV(state.SoundCpu.SPSR);
		SV(state.SoundCpu.Stopped);
		SV(state.Ppu.Scanline);
		SV(state.Ppu.Cycle);
		return;
	}

	string discName = FolderUtilities::GetFilename(_nextDisc, true);
	vector<uint8_t> nextDisc(discName.begin(), discName.end());
	SVVector(nextDisc);
	SV(_openDriveCounter);

	uint32_t stateSize = 0;
	if(s.IsSaving()) {
		stateSize = s.WriteArray("stateData.data()", [&](vector<uint8_t>& out) { _core->SaveState(out); });
		SV(stateSize); //Needed by the versions before 2.2.1.4
	} else {
		uint8_t* stateData = s.ReadArray("stateData.data()", stateSize);
		if(!stateData || !_core->LoadState(stateData, stateSize)) {
			s.SetErrorFlag();
		}

		_nextDisc.clear();
		for(string& disc : GetDiscList()) {
			if(FolderUtilities::GetFilename(disc, true) == string(nextDisc.begin(), nextDisc.end())) {
				_nextDisc = disc;
			}
		}
		if(_nextDisc.empty()) {
			_openDriveCounter = 0;
		}
		UpdateCurrentDisc();

		if(_emu->InternalGetDebugger()) {
			UpdateInstructions();
			GetDebugger(DreamcastCpuId::Main)->UpdatePreviousInstruction();
			GetDebugger(DreamcastCpuId::Sound)->UpdatePreviousInstruction();
		}
	}
}
