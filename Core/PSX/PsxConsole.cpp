#include "pch.h"
#include <chrono>
#include <thread>
#include "PSX/PsxConsole.h"
#include "PSX/PsxControlManager.h"
#include "PSX/PsxDefaultVideoFilter.h"
#include "PSX/Debugger/PsxDebugger.h"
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
#include "Shared/FirmwareHelper.h"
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

PsxConsole::PsxConsole(Emulator* emu)
{
	_emu = emu;
	_frameBuffer = new uint32_t[PsxCore::MaxWidth * 2 * PsxCore::MaxHeight];
	memset(_frameBuffer, 0, PsxCore::MaxWidth * 2 * PsxCore::MaxHeight * sizeof(uint32_t));
	_frameSize = { 320, 240 };
	_pictureSize = _frameSize;
}

PsxConsole::~PsxConsole()
{
	if(_vibration[0] || _vibration[1]) {
		KeyManager::SetForceFeedback(0);
	}
	delete[] _frameBuffer;
}

LoadRomResult PsxConsole::LoadRom(VirtualFile& romFile)
{
	string ext = romFile.GetFileExtension();
	bool isProgram = ext == ".exe" || ext == ".psx" || ext == ".psexe";
	if(romFile.IsArchive()) {
		if(ext != ".cue") {
			MessageManager::DisplayMessage("Error", "Discs can't be opened from an archive: extract all the files first.");
			return LoadRomResult::Failure;
		}
		return LoadRomResult::UnknownType;
	}

	_romPath = romFile.GetFilePath();
	bool isPsxDisc = false;
	PsxDiscInfo info;
	if(!PsxCore::ReadDiscInfo(_romPath, isPsxDisc, info) || !isPsxDisc) {
		if(ext == ".cue") {
			//Another console's disc
			return LoadRomResult::UnknownType;
		}
		//The other consoles whose discs are in this type of file have already tried to load it
		MessageManager::DisplayMessage("Error", (isProgram ? "This file isn't a PlayStation program: " : "This file isn't the disc of a supported console: ") + romFile.GetFileName());
		return LoadRomResult::Failure;
	}
	LogDiscInfo(romFile, info);

	PsxConfig& cfg = _emu->GetSettings()->GetPsxConfig();
	PsxSettings settings;
	settings.DiscPath = _romPath;
	settings.Region = (PsxRegion)cfg.Region;
	settings.SkipIntro = cfg.SkipIntro;
	if(!LoadBios(settings, settings.Region == PsxRegion::Auto ? info.Region : settings.Region)) {
		return LoadRomResult::Failure;
	}

	_core = PsxCore::Create(this, settings);
	if(!_core) {
		return LoadRomResult::Failure;
	}

	vector<string> discs = GetDiscList();
	_saveName = FolderUtilities::GetFilename(ext == ".m3u" || discs.empty() ? _romPath : discs[0], false);
	LoadMemoryCards();

	UpdateCurrentDisc();
	RegisterMemory();
	_controlManager.reset(new PsxControlManager(_emu));
	UpdateCheats();
	return LoadRomResult::Success;
}

static const char* GetRegionName(PsxRegion region)
{
	switch(region) {
		case PsxRegion::Japan: return "Japan";
		case PsxRegion::Europe: return "Europe";
		default: return "North America";
	}
}

void PsxConsole::LogDiscInfo(VirtualFile& romFile, const PsxDiscInfo& info)
{
	MessageManager::Log("-----------------------------");
	MessageManager::Log("File: " + romFile.GetFileName());
	if(!info.IsProgram) {
		MessageManager::Log("Title: " + info.Title);
		MessageManager::Log("Product number: " + info.ProductId);
	}
	MessageManager::Log(string("Region: ") + GetRegionName(info.Region));
	MessageManager::Log("-----------------------------");
}

//Most games don't need the console's own BIOS: there is a free one in the emulation core (OpenBIOS)
bool PsxConsole::LoadBios(PsxSettings& settings, PsxRegion region)
{
	PsxConfigBios mode = _emu->GetSettings()->GetPsxConfig().Bios;
	if(mode != PsxConfigBios::BuiltIn) {
		FirmwareType type = region == PsxRegion::Japan ? FirmwareType::PsxJapan : (region == PsxRegion::Europe ? FirmwareType::PsxEurope : FirmwareType::PsxUsa);
		auto isRightBios = [=](const vector<uint8_t>& bios) {
			PsxBiosInfo info = PsxCore::GetBiosInfo(bios);
			return info.IsBios && info.Region == region;
		};
		if(!FirmwareHelper::LoadPsxBios(_emu, type, settings.Bios, isRightBios, mode == PsxConfigBios::Console)) {
			return false;
		}
	}

	if(settings.Bios.empty()) {
		MessageManager::Log("BIOS: built-in (OpenBIOS)");
	} else {
		PsxBiosInfo info = PsxCore::GetBiosInfo(settings.Bios);
		MessageManager::Log("BIOS: " + (info.IsBios ? "version " + info.Version + " (" + GetRegionName(info.Region) + ")" : string("unknown")));
	}
	return true;
}

//The files are the same as those of most other emulators (.mcr, .mcd...): the 128 KB of the card, without a header
static string GetMemoryCardExtension(int slot)
{
	return "_" + std::to_string(slot + 1) + ".mcr";
}

void PsxConsole::LoadMemoryCards()
{
	for(int i = 0; i < 2; i++) {
		vector<uint8_t> card = _emu->GetBatteryManager()->LoadBattery(_saveName + GetMemoryCardExtension(i));
		if(card.size() == PsxCore::MemoryCardSize) {
			_core->SetMemoryCard(i, card);
		}
		_savedMemoryCards[i] = _core->GetMemoryCard(i);
	}
	_core->WasMemoryCardWritten();
}

MemoryType PsxConsole::GetMemoryType(PsxMemoryId id)
{
	switch(id) {
		case PsxMemoryId::WorkRam: return MemoryType::PsxWorkRam;
		case PsxMemoryId::Scratchpad: return MemoryType::PsxScratchpad;
		case PsxMemoryId::VideoRam: return MemoryType::PsxVideoRam;
		case PsxMemoryId::SoundRam: return MemoryType::PsxSoundRam;
		case PsxMemoryId::MemoryCard1: return MemoryType::PsxMemoryCard1;
		case PsxMemoryId::MemoryCard2: return MemoryType::PsxMemoryCard2;
		case PsxMemoryId::Bios: return MemoryType::PsxBootRom;
		default: return MemoryType::None;
	}
}

PsxMemoryId PsxConsole::GetMemoryId(MemoryType type)
{
	switch(type) {
		case MemoryType::PsxWorkRam: return PsxMemoryId::WorkRam;
		case MemoryType::PsxScratchpad: return PsxMemoryId::Scratchpad;
		case MemoryType::PsxVideoRam: return PsxMemoryId::VideoRam;
		case MemoryType::PsxSoundRam: return PsxMemoryId::SoundRam;
		case MemoryType::PsxMemoryCard1: return PsxMemoryId::MemoryCard1;
		case MemoryType::PsxMemoryCard2: return PsxMemoryId::MemoryCard2;
		case MemoryType::PsxBootRom: return PsxMemoryId::Bios;
		default: return PsxMemoryId::None;
	}
}

void PsxConsole::RegisterMemory()
{
	for(int i = 1; i < (int)PsxMemoryId::Count; i++) {
		uint32_t size = 0;
		uint8_t* memory = _core->GetMemory((PsxMemoryId)i, size);
		if(memory && size > 0) {
			_emu->RegisterMemory(GetMemoryType((PsxMemoryId)i), memory, size);
		}
	}
}

void PsxConsole::ProcessMemoryMoved()
{
	if(_core) {
		RegisterMemory();
	}
}

void PsxConsole::Reset()
{
	_core->Reset();
}

void PsxConsole::UpdateSettings()
{
	PsxConfig& cfg = _emu->GetSettings()->GetPsxConfig();
	_core->SetVideoOptions((PsxDeinterlaceMode)cfg.DeinterlaceMode);
	_core->SetMemoryCardConnected(0, cfg.MemoryCard1);
	_core->SetMemoryCardConnected(1, cfg.MemoryCard2);

	_instructionHooks = NeedInstructionHooks();
	_core->SetHooks(_instructionHooks, _emu->IsDebugging());
}

bool PsxConsole::NeedInstructionHooks()
{
	//Games are slower when the debugger is called before each instruction: only do it for the tools that need it
	Debugger* debugger = _emu->InternalGetDebugger();
	return debugger && (_emu->GetSettings()->CheckDebuggerFlag(DebuggerFlags::PsxDebuggerEnabled) || _emu->GetSettings()->CheckDebuggerFlag(DebuggerFlags::ProcessorToolsEnabled) || debugger->GetTraceLogger(CpuType::Psx)->IsEnabled() || debugger->GetCpuDebugger(CpuType::Psx)->IsStepBackRequested() || debugger->GetScriptManager()->HasCpuMemoryCallbacks());
}

void PsxConsole::ProcessDiscChange()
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
			MessageManager::DisplayMessage("PlayStation", "Disc in the drive: " + name);
		} else {
			MessageManager::DisplayMessage("Error", "CouldNotLoadFile", name);
		}
		_nextDisc.clear();
		UpdateCurrentDisc();
	}
}

void PsxConsole::UpdateCurrentDisc()
{
	auto lock = _discLock.AcquireSafe();
	_currentDisc = _openDriveCounter > 0 ? _nextDisc : _core->GetDisc();
}

void PsxConsole::UpdateVibration(const PsxFrame& frame)
{
	uint16_t vibration[2] = {};
	if(_emu->GetSettings()->GetPsxConfig().Vibration) {
		for(int i = 0; i < PsxInput::DeviceCount; i++) {
			vibration[0] = std::max<uint16_t>(vibration[0], frame.Rumble[i][0] * 0x101);
			vibration[1] = std::max<uint16_t>(vibration[1], frame.Rumble[i][1] * 0x101);
		}
	}
	if(vibration[0] != _vibration[0] || vibration[1] != _vibration[1]) {
		_vibration[0] = vibration[0];
		_vibration[1] = vibration[1];
		KeyManager::SetForceFeedback(_vibration[0], _vibration[1]);
	}
}

void PsxConsole::RunFrame()
{
	UpdateSettings();
	ProcessDiscChange();
	_emu->ProcessEvent(EventType::StartFrame, CpuType::Psx);

	PsxInput input;
	_controlManager->GetInput(input, _pictureSize);
	_controlManager->SetInputReadFlag();

	PsxFrame frame;
	if(_core->RunFrame(input, frame)) {
		_emu->GetSoundMixer()->PlayAudioBuffer((int16_t*)frame.Audio, frame.AudioCount, PsxCore::AudioRate);
		UpdateFrameBuffer(frame);
		UpdateVibration(frame);
	} else {
		//Another PlayStation game (e.g. the history viewer's) is stopped in the debugger
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(10));
	}

	if(_core->WasMemoryCardWritten()) {
		_saveDelay = 60;
	} else if(_saveDelay > 0 && --_saveDelay == 0) {
		//Write the file soon after the game has saved, instead of only when the game is closed
		SaveBattery();
	}

	_emu->ProcessEvent(EventType::EndFrame, CpuType::Psx);
	_frameCount++;
	_emu->GetNotificationManager()->SendNotification(ConsoleNotificationType::PpuFrameDone);

	double scale = _frameSize.Width > 400 ? 0.5 : 1.0;
	RenderedFrame renderedFrame(_frameBuffer, _frameSize.Width, _frameSize.Height, scale, _frameCount, _controlManager->GetPortStates());
	bool rewinding = _emu->GetRewindManager()->IsRewinding();
	_emu->GetVideoDecoder()->UpdateFrame(renderedFrame, rewinding, rewinding);

	ProcessDebuggerEndOfFrame();

	_emu->ProcessEndOfFrame();
	_controlManager->UpdateControlDevices();
	_controlManager->UpdateInputState();
}

void PsxConsole::ProcessDebuggerEndOfFrame()
{
	if(_emu->InternalGetDebugger()) {
		//The debugger's windows can always stop the console here, also when the debugger isn't called for each instruction
		UpdateInstruction();
		GetDebugger()->ProcessEndOfFrame(_instructionHooks);
	}
}

PsxDebugger* PsxConsole::GetDebugger()
{
	return (PsxDebugger*)_emu->InternalGetDebugger()->GetCpuDebugger(CpuType::Psx);
}

void PsxConsole::UpdateFrameBuffer(const PsxFrame& frame)
{
	//The pictures have 256 to 700 pixels and 240 to 576 lines. When one of the two is doubled, always double the other one, too.
	bool highResX = frame.Width > 400;
	bool highResY = frame.Interlaced;
	uint32_t width = highResY && !highResX ? frame.Width * 2 : frame.Width;
	uint32_t repeatLines = highResX && !highResY ? 2 : 1;

	uint32_t* out = _frameBuffer;
	for(int y = 0; y < frame.Height; y++) {
		int lineWidth = 0;
		const uint32_t* in = frame.GetLine(y, lineWidth);
		if(lineWidth == (int)width) {
			memcpy(out, in, width * sizeof(uint32_t));
		} else if(lineWidth * 2 == (int)width) {
			for(int x = 0; x < lineWidth; x++) {
				out[x * 2] = in[x];
				out[x * 2 + 1] = in[x];
			}
		} else if(lineWidth > 0) {
			for(uint32_t x = 0; x < width; x++) {
				out[x] = in[x * lineWidth / width];
			}
		} else {
			memset(out, 0, width * sizeof(uint32_t));
		}
		out += width;

		if(repeatLines == 2) {
			memcpy(out, out - width, width * sizeof(uint32_t));
			out += width;
		}
	}

	_frameSize = { width, frame.Height * repeatLines };
	bool isHighRes = width > 400;
	_pictureSize = isHighRes ? FrameInfo { _frameSize.Width / 2, _frameSize.Height / 2 } : _frameSize;
}

void PsxConsole::UpdateCheats()
{
	vector<PsxCore::Cheat> cheats;
	for(CheatCode& cheat : _emu->GetCheatManager()->GetCheats()) {
		string code = cheat.Code;
		if(cheat.Type == CheatType::PsxGameShark && code.size() == 12) {
			cheats.push_back({ (uint32_t)HexUtilities::FromHex(code.substr(0, 8)), (uint16_t)HexUtilities::FromHex(code.substr(8, 4)) });
		}
	}
	_core->SetCheats(cheats);
}

void PsxConsole::ProcessNotification(ConsoleNotificationType type, void* parameter)
{
	if(type == ConsoleNotificationType::CheatsChanged && _core) {
		UpdateCheats();
	}
}

void PsxConsole::SaveBattery()
{
	if(_core) {
		for(int i = 0; i < 2; i++) {
			//Don't create files for games that don't save anything
			vector<uint8_t> card = _core->GetMemoryCard(i);
			if(!card.empty() && card != _savedMemoryCards[i]) {
				_emu->GetBatteryManager()->SaveBattery(_saveName + GetMemoryCardExtension(i), card.data(), (uint32_t)card.size());
				_savedMemoryCards[i] = card;
			}
		}
	}
}

BaseControlManager* PsxConsole::GetControlManager()
{
	return _controlManager.get();
}

ConsoleRegion PsxConsole::GetRegion()
{
	if(_core->IsPal()) {
		return ConsoleRegion::Pal;
	}
	return _core->GetDiscInfo().Region == PsxRegion::Japan ? ConsoleRegion::NtscJapan : ConsoleRegion::Ntsc;
}

ConsoleType PsxConsole::GetConsoleType()
{
	return ConsoleType::Psx;
}

vector<CpuType> PsxConsole::GetCpuTypes()
{
	return { CpuType::Psx };
}

RomFormat PsxConsole::GetRomFormat()
{
	return _core->GetDiscInfo().IsProgram ? RomFormat::PsxExe : RomFormat::PsxCdRom;
}

double PsxConsole::GetFps()
{
	return _core->GetFps();
}

BaseVideoFilter* PsxConsole::GetVideoFilter(bool getDefaultFilter)
{
	return new PsxDefaultVideoFilter(_emu);
}

PpuFrameInfo PsxConsole::GetPpuFrame()
{
	PpuFrameInfo frame = {};
	frame.FirstScanline = 0;
	frame.FrameCount = _frameCount;
	frame.Width = _frameSize.Width;
	frame.Height = _frameSize.Height;
	frame.ScanlineCount = _core->IsPal() ? 314 : 263;
	frame.CycleCount = 3413;
	frame.FrameBufferSize = frame.Width * frame.Height * sizeof(uint32_t);
	frame.FrameBuffer = (uint8_t*)_frameBuffer;
	return frame;
}

uint32_t PsxConsole::GetFrameCount()
{
	return _frameCount;
}

string PsxConsole::GetHash(HashType hashType)
{
	//The discs are too big to read them completely: use what identifies the game
	const PsxDiscInfo& info = _core->GetDiscInfo();
	string text = info.ProductId + "|" + GetRegionName(info.Region) + "|" + info.Title;
	vector<uint8_t> data(text.begin(), text.end());
	if(info.IsProgram) {
		VirtualFile file(_romPath);
		file.ReadFile(data);
	}
	return SHA1::GetHash(data);
}

uint64_t PsxConsole::GetMasterClock()
{
	return _core->GetClock();
}

uint32_t PsxConsole::GetMasterClockRate()
{
	return PsxCore::ClockRate;
}

AudioTrackInfo PsxConsole::GetAudioTrackInfo()
{
	return {};
}

void PsxConsole::ProcessAudioPlayerAction(AudioPlayerActionParams p)
{
}

vector<string> PsxConsole::GetDiscList()
{
	return PsxCore::GetDiscList(_romPath);
}

string PsxConsole::GetCurrentDisc()
{
	auto lock = _discLock.AcquireSafe();
	return _hasDiscRequest ? _requestedDisc : _currentDisc;
}

void PsxConsole::ChangeDisc(string path)
{
	auto lock = _discLock.AcquireSafe();
	_requestedDisc = path;
	_hasDiscRequest = true;
}

AddressInfo PsxConsole::GetAbsoluteAddress(uint32_t relAddress)
{
	if(relAddress < DebugUtilities::PsxHardwarePosition) {
		return { (int32_t)relAddress, MemoryType::PsxWorkRam };
	} else if(relAddress < DebugUtilities::PsxHardwarePosition + 0x400) {
		return { (int32_t)(relAddress - DebugUtilities::PsxHardwarePosition), MemoryType::PsxScratchpad };
	} else if(relAddress >= DebugUtilities::PsxBiosPosition && relAddress < DebugUtilities::PsxMemorySize) {
		return { (int32_t)(relAddress - DebugUtilities::PsxBiosPosition), MemoryType::PsxBootRom };
	}
	return { -1, MemoryType::None };
}

AddressInfo PsxConsole::GetAbsoluteAddress(AddressInfo& relAddress)
{
	return GetAbsoluteAddress((uint32_t)relAddress.Address);
}

AddressInfo PsxConsole::GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType)
{
	switch(absAddress.Type) {
		case MemoryType::PsxWorkRam: return { absAddress.Address, MemoryType::PsxMemory };
		case MemoryType::PsxScratchpad: return { absAddress.Address + (int32_t)DebugUtilities::PsxHardwarePosition, MemoryType::PsxMemory };
		case MemoryType::PsxBootRom: return { absAddress.Address + (int32_t)DebugUtilities::PsxBiosPosition, MemoryType::PsxMemory };
		default: return { -1, MemoryType::None };
	}
}

uint8_t PsxConsole::DebugRead(uint32_t addr)
{
	AddressInfo target = GetAbsoluteAddress(addr);
	return target.Address >= 0 ? ReadMemory(target.Type, target.Address) : 0;
}

void PsxConsole::DebugWrite(uint32_t addr, uint8_t value)
{
	AddressInfo target = GetAbsoluteAddress(addr);
	if(target.Address >= 0) {
		WriteMemory(target.Type, target.Address, value);
	}
}

uint8_t PsxConsole::ReadMemory(MemoryType type, uint32_t offset)
{
	return _core->ReadMemory(GetMemoryId(type), offset);
}

void PsxConsole::WriteMemory(MemoryType type, uint32_t offset, uint8_t value)
{
	_core->WriteMemory(GetMemoryId(type), offset, value);
}

PsxCpuState PsxConsole::GetCpuState(bool withGte)
{
	PsxRegisters regs = _core->GetRegisters(withGte);
	PsxCpuState state = {};
	state.CycleCount = _core->GetClock();
	memcpy(state.R, regs.R, sizeof(state.R));
	state.HI = regs.HI;
	state.LO = regs.LO;
	state.PC = regs.PC;
	state.SR = regs.SR;
	state.CAUSE = regs.CAUSE;
	state.EPC = regs.EPC;
	state.BADA = regs.BADA;
	state.BPC = regs.BPC;
	state.BDA = regs.BDA;
	state.TAR = regs.TAR;
	state.DCIC = regs.DCIC;
	state.BDAM = regs.BDAM;
	state.BPCM = regs.BPCM;
	memcpy(state.GteData, regs.GteData, sizeof(state.GteData));
	memcpy(state.GteControl, regs.GteControl, sizeof(state.GteControl));
	state.LoadRegister = regs.LoadRegister;
	state.LoadValue = regs.LoadValue;
	state.IsDelaySlot = regs.IsDelaySlot;
	state.Halted = regs.Halted;
	return state;
}

void PsxConsole::SetCpuState(PsxCpuState& state)
{
	PsxRegisters regs = _core->GetRegisters();
	uint32_t pc = regs.PC;
	memcpy(regs.R, state.R, sizeof(regs.R));
	regs.HI = state.HI;
	regs.LO = state.LO;
	regs.SR = state.SR;
	regs.CAUSE = state.CAUSE;
	regs.EPC = state.EPC;
	memcpy(regs.GteData, state.GteData, sizeof(regs.GteData));
	memcpy(regs.GteControl, state.GteControl, sizeof(regs.GteControl));
	_core->SetRegisters(regs);
	if(state.PC != pc) {
		_core->SetProgramCounter(state.PC);
	}
	UpdateInstruction();
}

void PsxConsole::UpdateInstruction()
{
	PsxRegisters regs = _core->GetRegisters(false);
	_instruction = { DebugUtilities::GetPsxPosition(regs.PC), regs.OpCode };
}

PsxPpuState PsxConsole::GetPpuState()
{
	PsxPpuState state = {};
	state.FrameCount = _frameCount;
	_core->GetScreenPosition(state.Scanline, state.Cycle);
	return state;
}

PsxState PsxConsole::GetState()
{
	PsxState state = {};
	state.Cpu = GetCpuState(true);
	state.Ppu = GetPpuState();
	return state;
}

void PsxConsole::GetConsoleState(BaseState& state, ConsoleType consoleType)
{
	(PsxState&)state = GetState();
}

void PsxConsole::ProcessLogMessage(bool isError, const char* message)
{
	if(isError) {
		MessageManager::DisplayMessage("PlayStation", message);
	} else {
		MessageManager::Log(string("[PlayStation] ") + message);
	}
}

uint8_t PsxConsole::ProcessInstruction(uint32_t pc, uint32_t opCode)
{
	_instructionNeeds = PsxInstructionNeeds::SeeAgain | PsxInstructionNeeds::SeeNext;
	uint32_t position = DebugUtilities::GetPsxPosition(pc);
	if(position < DebugUtilities::PsxMemorySize) {
		//(The programs that are opened without a disc start in the memory of the parallel port, which the debugger doesn't show)
		_instruction = { position, opCode };
		_emu->ProcessInstruction<CpuType::Psx>();
	}
	return _instructionNeeds;
}

void PsxConsole::ProcessInstructionCount(uint32_t pc, uint32_t count)
{
	Debugger* debugger = _emu->InternalGetDebugger();
	if(debugger) {
		((PsxDebugger*)debugger->GetCpuDebugger(CpuType::Psx))->ProcessInstructionCount(DebugUtilities::GetPsxPosition(pc), count);
	}
}

void PsxConsole::ProcessInterrupt(uint32_t returnAddress, uint32_t address)
{
	uint32_t position = DebugUtilities::GetPsxPosition(returnAddress);
	if(position < DebugUtilities::PsxMemorySize) {
		_emu->ProcessInterrupt<CpuType::Psx>(position, DebugUtilities::GetPsxPosition(address), false);
	}
}

void PsxConsole::ProcessRead(uint32_t addr, uint32_t& value, uint8_t size, bool isDma)
{
	MemoryOperationType type = isDma ? MemoryOperationType::DmaRead : MemoryOperationType::Read;
	uint32_t position = DebugUtilities::GetPsxPosition(addr);
	if(position < DebugUtilities::PsxMemorySize) {
		switch(size) {
			case 1: _emu->ProcessMemoryRead<CpuType::Psx, 1>(position, value, type); break;
			case 2: _emu->ProcessMemoryRead<CpuType::Psx, 2>(position, value, type); break;
			case 4: _emu->ProcessMemoryRead<CpuType::Psx, 4>(position, value, type); break;
		}
	}
}

void PsxConsole::ProcessWrite(uint32_t addr, uint32_t& value, uint8_t size, bool isDma)
{
	MemoryOperationType type = isDma ? MemoryOperationType::DmaWrite : MemoryOperationType::Write;
	uint32_t position = DebugUtilities::GetPsxPosition(addr);
	if(position < DebugUtilities::PsxMemorySize) {
		switch(size) {
			case 1: _emu->ProcessMemoryWrite<CpuType::Psx, 1>(position, value, type); break;
			case 2: _emu->ProcessMemoryWrite<CpuType::Psx, 2>(position, value, type); break;
			case 4: _emu->ProcessMemoryWrite<CpuType::Psx, 4>(position, value, type); break;
		}
	}
}

void PsxConsole::Serialize(Serializer& s)
{
	SV(_controlManager);
	SV(_frameCount);

	if(s.GetFormat() == SerializeFormat::Map) {
		//Used by Lua scripts: only the processor's registers and the position on the screen
		PsxState state = GetState();
		SVArray(state.Cpu.R, 32);
		SV(state.Cpu.PC);
		SV(state.Cpu.HI);
		SV(state.Cpu.LO);
		SV(state.Cpu.SR);
		SV(state.Cpu.CAUSE);
		SV(state.Cpu.EPC);
		SVArray(state.Cpu.GteData, 32);
		SVArray(state.Cpu.GteControl, 32);
		SV(state.Ppu.Scanline);
		SV(state.Ppu.Cycle);
		return;
	}

	string discName = FolderUtilities::GetFilename(_nextDisc, true);
	vector<uint8_t> nextDisc(discName.begin(), discName.end());
	SVVector(nextDisc);
	SV(_openDriveCounter);

	if(s.IsSaving()) {
		s.WriteArray("stateData.data()", [&](vector<uint8_t>& out) { _core->SaveState(out); });
	} else {
		uint32_t stateSize = 0;
		uint8_t* stateData = s.ReadArray("stateData.data()", stateSize);
		if(!stateData || !_core->LoadState(stateData, stateSize)) {
			s.SetErrorFlag();
		}

		if(_emu->InternalGetDebugger()) {
			GetDebugger()->UpdatePreviousInstruction();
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
	}
}
