#include "pch.h"
#include "Arcade/ArcadeConsole.h"
#include "Arcade/ArcadeBoard.h"
#include "Arcade/ArcadeControlManager.h"
#include "Arcade/ArcadeDefaultVideoFilter.h"
#include "Arcade/ArcadeM68k.h"
#include "Arcade/ArcadeRomLoader.h"
#include "Arcade/ArcadeZ80.h"
#include "Arcade/Cps1/Cps1Board.h"
#include "Arcade/Debugger/ArcadeDebugger.h"
#include "Debugger/Debugger.h"
#include "Shared/CheatManager.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/EventType.h"
#include "Shared/MemoryType.h"
#include "Shared/NotificationManager.h"
#include "Shared/RenderedFrame.h"
#include "Shared/RewindManager.h"
#include "Shared/Video/VideoDecoder.h"
#include "Utilities/Serializer.h"
#include "Utilities/sha1.h"
#include "Utilities/VirtualFile.h"

ArcadeConsole::ArcadeConsole(Emulator* emu)
{
	_emu = emu;
}

ArcadeConsole::~ArcadeConsole()
{
}

LoadRomResult ArcadeConsole::LoadRom(VirtualFile& romFile)
{
	bool isArcadeGame = false;
	unique_ptr<ArcadeRomSet> roms = ArcadeRomLoader::Load(romFile.GetFilePath(), isArcadeGame);
	if(!roms) {
		return isArcadeGame ? LoadRomResult::Failure : LoadRomResult::UnknownType;
	}

	_gameTable = roms->Table;
	_gameInfo = roms->Game;

	vector<uint8_t> content;
	for(vector<uint8_t>& region : roms->Regions) {
		content.insert(content.end(), region.begin(), region.end());
	}
	_hash = SHA1::GetHash(content);

	_cpu.reset(new ArcadeM68k());
	_soundCpu.reset(new ArcadeZ80());
	_controlManager.reset(new ArcadeControlManager(_emu, *_gameTable, _gameTable->InputSets[_gameInfo->InputSet]));
	_board.reset(new Cps1Board(_emu, this, _cpu.get(), _soundCpu.get(), roms));

	_cpu->Init(_emu, _board.get());
	_soundCpu->Init(_emu, _board.get());
	_board->LoadBattery();

	_soundCpu->Reset();
	_cpu->PowerOn();
	_board->PowerOn();
	return LoadRomResult::Success;
}

void ArcadeConsole::InitializeRam(uint8_t* memory, uint32_t size)
{
	_emu->GetSettings()->InitializeRam(_emu->GetSettings()->GetArcadeConfig().RamPowerOnState, memory, size);
}

string ArcadeConsole::GetDescription()
{
	//First line: title and normal positions of the 3 groups of switches (A: bits 0-7, B: 8-15, C: 16-23)
	const ArcadeInputSet& inputs = _gameTable->InputSets[_gameInfo->InputSet];
	uint32_t defaults = 0;
	for(int i = 0; i < 3; i++) {
		defaults |= (inputs.Defaults[(int)ArcadePort::DswA + i] & 0xFF) << (i * 8);
	}
	std::ostringstream out;
	out << _gameInfo->Title << "\t" << defaults;

	//Other lines: name, mask, condition (mask, value, and 1 if the value has to be the same), then the value and the name of each position
	auto getShift = [](ArcadePort port) { return ((int)port - (int)ArcadePort::DswA) * 8; };
	for(int i = 0; i < inputs.SwitchCount; i++) {
		const ArcadeSwitch& info = _gameTable->Switches[inputs.FirstSwitch + i];
		out << "\n";
		out << info.Name << "\t" << ((uint32_t)info.Mask << getShift(info.Port));
		if(info.ConditionPort == ArcadePort::None) {
			out << "\t0\t0\t1";
		} else {
			int shift = getShift(info.ConditionPort);
			out << "\t" << ((uint32_t)info.ConditionMask << shift) << "\t" << ((uint32_t)info.ConditionValue << shift) << "\t" << (info.ConditionEquals ? 1 : 0);
		}
		for(int j = 0; j < info.SettingCount; j++) {
			const ArcadeSwitchSetting& setting = _gameTable->SwitchSettings[info.FirstSetting + j];
			out << "\t" << ((uint32_t)setting.Value << getShift(info.Port)) << "\t" << setting.Name;
		}
	}
	return out.str();
}

void ArcadeConsole::Reset()
{
	//The boards have no reset button for the players: behave like power cycle
	_emu->ReloadRom(true);
}

void ArcadeConsole::RunFrame()
{
	uint32_t frame = _board->GetFrameCount();
	while(frame == _board->GetFrameCount()) {
		_cpu->Exec();
	}
	_board->EndFrame();
	ProcessEndOfFrame();
}

void ArcadeConsole::ProcessEndOfFrame()
{
	_emu->ProcessEvent(EventType::EndFrame, CpuType::ArcadeM68k);
	_emu->GetNotificationManager()->SendNotification(ConsoleNotificationType::PpuFrameDone);

	RenderedFrame frame(_board->GetFrameBuffer(), _board->GetWidth(), _board->GetHeight(), 1.0, _board->GetFrameCount(), _controlManager->GetPortStates());
	bool rewinding = _emu->GetRewindManager()->IsRewinding();
	_emu->GetVideoDecoder()->UpdateFrame(frame, rewinding, rewinding);

	_emu->GetCheatManager()->RefreshRamCheats(CpuType::ArcadeM68k);
	if(_emu->InternalGetDebugger()) {
		for(CpuType cpuType : { CpuType::ArcadeM68k, CpuType::ArcadeZ80 }) {
			((ArcadeDebugger*)_emu->InternalGetDebugger()->GetCpuDebugger(cpuType))->ProcessEndOfFrame();
		}
	}

	_emu->ProcessEndOfFrame();
	_controlManager->UpdateControlDevices();
	_controlManager->UpdateInputState();
}

void ArcadeConsole::SaveBattery()
{
	if(_board) {
		_board->SaveBattery();
	}
}

BaseControlManager* ArcadeConsole::GetControlManager()
{
	return _controlManager.get();
}

ConsoleRegion ArcadeConsole::GetRegion()
{
	return ConsoleRegion::Ntsc;
}

ConsoleType ArcadeConsole::GetConsoleType()
{
	return ConsoleType::Arcade;
}

vector<CpuType> ArcadeConsole::GetCpuTypes()
{
	return { CpuType::ArcadeM68k, CpuType::ArcadeZ80 };
}

RomFormat ArcadeConsole::GetRomFormat()
{
	return RomFormat::Arcade;
}

double ArcadeConsole::GetFps()
{
	return _board->GetFps();
}

BaseVideoFilter* ArcadeConsole::GetVideoFilter(bool getDefaultFilter)
{
	return new ArcadeDefaultVideoFilter(_emu);
}

void ArcadeConsole::GetScreenRotationOverride(uint32_t& rotation)
{
	if(_emu->GetSettings()->GetArcadeConfig().AutoRotate && _gameInfo->Rotation) {
		rotation = _gameInfo->Rotation;
	}
}

string ArcadeConsole::GetHash(HashType hashType)
{
	return hashType == HashType::Sha1 || hashType == HashType::Sha1Cheat ? _hash : "";
}

PpuFrameInfo ArcadeConsole::GetPpuFrame()
{
	PpuFrameInfo frame = {};
	frame.FirstScanline = _board->GetFirstScanline();
	frame.FrameCount = _board->GetFrameCount();
	frame.Width = _board->GetWidth();
	frame.Height = _board->GetHeight();
	frame.ScanlineCount = _board->GetScanlineCount();
	frame.CycleCount = _board->GetCyclesPerScanline();
	frame.FrameBufferSize = frame.Width * frame.Height * sizeof(uint16_t);
	frame.FrameBuffer = (uint8_t*)_board->GetFrameBuffer();
	return frame;
}

uint32_t ArcadeConsole::GetFrameCount()
{
	return _board->GetFrameCount();
}

uint64_t ArcadeConsole::GetMasterClock()
{
	return _cpu->GetCycleCount();
}

uint32_t ArcadeConsole::GetMasterClockRate()
{
	return _board->GetClockRate();
}

AudioTrackInfo ArcadeConsole::GetAudioTrackInfo()
{
	return {};
}

void ArcadeConsole::ProcessAudioPlayerAction(AudioPlayerActionParams p)
{
}

AddressInfo ArcadeConsole::GetAbsoluteAddress(AddressInfo& relAddress)
{
	if(relAddress.Type == MemoryType::ArcadeZ80Memory) {
		return _board->GetSoundAbsoluteAddress((uint16_t)relAddress.Address);
	}
	return _board->GetAbsoluteAddress(relAddress.Address);
}

AddressInfo ArcadeConsole::GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType)
{
	if(cpuType == CpuType::ArcadeZ80) {
		return { _board->GetSoundRelativeAddress(absAddress), MemoryType::ArcadeZ80Memory };
	}
	return { _board->GetRelativeAddress(absAddress), MemoryType::ArcadeMemory };
}

uint8_t ArcadeConsole::DebugRead(uint32_t addr, CpuType cpuType)
{
	if(cpuType == CpuType::ArcadeZ80) {
		return _board->SoundPeek((uint16_t)addr);
	}
	uint16_t value = _board->Peek(addr & 0xFFFFFE);
	return (addr & 0x01) ? (uint8_t)value : (value >> 8);
}

void ArcadeConsole::DebugReadAll(uint8_t* buffer, CpuType cpuType)
{
	if(cpuType == CpuType::ArcadeZ80) {
		for(uint32_t i = 0; i < 0x10000; i++) {
			buffer[i] = _board->SoundPeek((uint16_t)i);
		}
		return;
	}

	for(uint32_t addr = 0; addr < 0x1000000; addr += 0x10000) {
		if(addr >= 0x400000 && addr < 0xE00000 && (addr & 0xF00000) != 0x800000 && (addr & 0xF00000) != 0x900000) {
			//Nothing is connected here
			memset(buffer + addr, 0, 0x10000);
		} else {
			for(uint32_t i = addr; i < addr + 0x10000; i += 2) {
				uint16_t value = _board->Peek(i);
				buffer[i] = value >> 8;
				buffer[i + 1] = (uint8_t)value;
			}
		}
	}
}

void ArcadeConsole::DebugWrite(uint32_t addr, uint8_t value, CpuType cpuType)
{
	if(cpuType == CpuType::ArcadeZ80) {
		_board->DebugSoundWrite((uint16_t)addr, value);
	} else {
		_board->DebugWrite(addr, value);
	}
}

ArcadeState ArcadeConsole::GetState()
{
	ArcadeState state = {};
	state.Cpu = _cpu->GetState();
	state.SoundCpu = _soundCpu->GetState();
	_board->GetState(state);
	return state;
}

void ArcadeConsole::GetConsoleState(BaseState& state, ConsoleType consoleType)
{
	(ArcadeState&)state = GetState();
}

void ArcadeConsole::Serialize(Serializer& s)
{
	SV(_cpu);
	SV(_soundCpu);
	SV(_board);
	SV(_controlManager);
}
