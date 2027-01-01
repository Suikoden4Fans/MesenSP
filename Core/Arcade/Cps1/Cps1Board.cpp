// license:BSD-3-Clause
// copyright-holders:Paul Leaman
//
//The addresses and the differences of each game are the ones of MAME's driver (src/mame/capcom/cps1.cpp).
#include "pch.h"
#include "Arcade/Cps1/Cps1Board.h"
#include "Arcade/Cps1/Cps1Video.h"
#include "Arcade/Cps1/Kabuki.h"
#include "Arcade/Sound/Cps1SoundChips.h"
#include "Arcade/Sound/QSoundChip.h"
#include "Arcade/ArcadeClockChip.h"
#include "Arcade/ArcadeConsole.h"
#include "Arcade/ArcadeControlManager.h"
#include "Arcade/ArcadeEeprom.h"
#include "Arcade/ArcadeM68k.h"
#include "Arcade/ArcadeZ80.h"
#include "Shared/BatteryManager.h"
#include "Shared/Emulator.h"
#include "Shared/MemoryType.h"
#include "Utilities/Serializer.h"

Cps1Board::Cps1Board(Emulator* emu, ArcadeConsole* console, ArcadeM68k* cpu, ArcadeZ80* soundCpu, unique_ptr<ArcadeRomSet>& roms)
{
	_emu = emu;
	_console = console;
	_cpu = cpu;
	_soundCpu = soundCpu;
	_roms = std::move(roms);

	const ArcadeGameInfo& game = *_roms->Game;
	_type = game.Board;
	_change = game.Change;
	_config = &Cps1GameConfig::Configs[game.BoardConfig];
	_chipB = &Cps1GameConfig::ChipsB[_config->ChipB];

	switch(_type) {
		case ArcadeBoardType::Cps1Slow:
		case ArcadeBoardType::Cps1Dials:
		case ArcadeBoardType::Cps1Raster:
		case ArcadeBoardType::Cps1Sf2m3Slow: _clockRate = 10000000; break;
		default: _clockRate = 12000000; break;
	}
	_clocksPerLine = (uint32_t)((uint64_t)PixelsPerLine * _clockRate / PixelClock);

	bool hasQSound = _type == ArcadeBoardType::Cps1QSound;
	_map = AddressMap::Normal;
	if(hasQSound) {
		_map = AddressMap::QSound;
	} else if(_type == ArcadeBoardType::Cps1Sf2m3 || _type == ArcadeBoardType::Cps1Sf2m3Slow) {
		_map = AddressMap::Sf2m3;
	} else if(_type == ArcadeBoardType::Cps1Sf2m10) {
		_map = AddressMap::Sf2m10;
	}

	//Some copies have the switches on both halves of the bus
	_switchesOnBothHalves = _map == AddressMap::Sf2m3 || _map == AddressMap::Sf2m10 || _type == ArcadeBoardType::Cps1Varthb2 || _change == ArcadeGameChange::Sf2hack || _change == ArcadeGameChange::Sf2rk;
	_hasProtection = _change == ArcadeGameChange::Sf2rb || _change == ArcadeGameChange::Sf2rb2 || _change == ArcadeGameChange::Sf2dongb;

	vector<uint8_t>& program = _roms->GetRegion(ArcadeRegion::Program);
	program.resize(ProgramSize);
	if(_change == ArcadeGameChange::Pang3) {
		DecryptPang3();
	}
	_program = program.data();
	_programSize = std::clamp<uint32_t>((_roms->GetUsedSize(ArcadeRegion::Program) + 0x1FFFF) & ~0x1FFFF, 0x20000, ProgramSize);
	_emu->RegisterMemory(MemoryType::ArcadePrgRom, _program, _programSize);

	vector<uint8_t>& graphics = _roms->GetRegion(ArcadeRegion::Graphics);
	DecodeGraphics();
	_emu->RegisterMemory(MemoryType::ArcadeGraphicsRom, graphics.data(), (uint32_t)graphics.size());

	vector<uint8_t>& soundProgram = _roms->GetRegion(ArcadeRegion::SoundProgram);
	if(soundProgram.size() < 0x18000) {
		soundProgram.resize(0x18000);
	}
	if(_change == ArcadeGameChange::Slammast) {
		_rawSoundProgram = vector<uint8_t>(soundProgram.begin(), soundProgram.begin() + 0x8000);
	}
	if(_type == ArcadeBoardType::Cps1QSound) {
		_soundInstructions = Kabuki::DecryptProgram(soundProgram, _change);
		_soundOpCodes = _soundInstructions.data();
		_emu->RegisterMemory(MemoryType::ArcadeZ80OpCodes, _soundOpCodes, (uint32_t)_soundInstructions.size());
	} else {
		_soundOpCodes = soundProgram.data();
	}
	_soundProgram = soundProgram.data();
	_soundBankCount = ((uint32_t)soundProgram.size() - 0x10000) / 0x4000;
	_emu->RegisterMemory(MemoryType::ArcadeZ80Rom, _soundProgram, (uint32_t)soundProgram.size());

	vector<uint8_t>& samples = _roms->GetRegion(ArcadeRegion::Samples);
	if(samples.empty()) {
		samples.resize(0x40000, 0xFF);
	}
	_emu->RegisterMemory(MemoryType::ArcadeSampleRom, samples.data(), (uint32_t)samples.size());

	_video.reset(new Cps1Video(*_config, graphics, game.StarsOffset));
	_videoRam = _video->GetVideoRam();
	_emu->RegisterMemory(MemoryType::ArcadeVideoRam, _videoRam, Cps1Video::VideoRamSize);
	_emu->RegisterMemory(MemoryType::ArcadePaletteRam, _video->GetPaletteRam(), Cps1Video::PaletteSize * 2);

	_workRam = new uint8_t[WorkRamSize];
	_console->InitializeRam(_workRam, WorkRamSize);
	_emu->RegisterMemory(MemoryType::ArcadeWorkRam, _workRam, WorkRamSize);

	if(hasQSound) {
		_soundClockRate = 8000000;
		_sharedRam = new uint8_t[SharedRamSize];
		_console->InitializeRam(_sharedRam, SharedRamSize);
		_emu->RegisterMemory(MemoryType::ArcadeSharedRam, _sharedRam, SharedRamSize);
		_qsound = new QSoundChip(_emu, _soundCpu, samples);
		_sound.reset(_qsound);
	} else {
		_soundClockRate = 3579545;
		_soundRam = new uint8_t[SoundRamSize];
		_console->InitializeRam(_soundRam, SoundRamSize);
		_emu->RegisterMemory(MemoryType::ArcadeZ80Ram, _soundRam, SoundRamSize);
		_soundChips = new Cps1SoundChips(_emu, _soundCpu, samples);
		_sound.reset(_soundChips);
	}

	if(hasQSound || _type == ArcadeBoardType::Cps1Eeprom16) {
		_eeprom.reset(new ArcadeEeprom(hasQSound, _clockRate));
		_emu->RegisterMemory(MemoryType::ArcadeEeprom, _eeprom->GetData(), ArcadeEeprom::Size);
	}

	if(_type == ArcadeBoardType::Cps1Raster) {
		_clockChip.reset(new ArcadeClockChip(_clockRate));
		vector<uint8_t>& content = _roms->GetRegion(ArcadeRegion::Clock);
		memcpy(_clockChip->GetData(), content.data(), std::min<size_t>(content.size(), ArcadeClockChip::Size));
		_clockChip->SetTime(_emu->GetBatteryManager()->GetStartData(".rtc", ArcadeClockChip::GetCurrentTime()));
	}

	if(_map == AddressMap::Sf2m10) {
		_extraRam = new uint8_t[ExtraRamSize];
		_console->InitializeRam(_extraRam, ExtraRamSize);
	}

	_rasterReload[0] = 0x1FF;
	_rasterReload[1] = 0x1FF;
}

Cps1Board::~Cps1Board()
{
	delete[] _workRam;
	delete[] _soundRam;
	delete[] _sharedRam;
	delete[] _extraRam;
}

//Only the lower half of each word is encrypted
void Cps1Board::DecryptPang3()
{
	vector<uint8_t>& program = _roms->GetRegion(ArcadeRegion::Program);
	for(uint32_t addr = 0x80001; addr < 0x100000; addr += 2) {
		uint8_t value = program[addr];
		uint8_t result = 0;
		result ^= (value & 0x01) ? 0x04 : 0;
		result ^= (value & 0x02) ? 0x21 : 0;
		result ^= (value & 0x04) ? 0x01 : 0;
		result ^= (value & 0x08) ? 0 : 0x50;
		result ^= (value & 0x10) ? 0x40 : 0;
		result ^= (value & 0x20) ? 0x06 : 0;
		result ^= (value & 0x40) ? 0x08 : 0;
		result ^= (value & 0x80) ? 0 : 0x88;
		program[addr] = result;
	}
}

//Copies with another order of the graphics
void Cps1Board::DecodeGraphics()
{
	vector<uint8_t>& graphics = _roms->GetRegion(ArcadeRegion::Graphics);
	if(_change == ArcadeGameChange::Sf2rk) {
		//The first and the last bit are swapped, but not in the ROMs for the new pictures
		for(uint32_t i = 0; i < graphics.size(); i++) {
			if(i < 0x400000 || i >= 0x480000) {
				uint8_t value = graphics[i];
				graphics[i] = (value & 0x7E) | (value << 7) | (value >> 7);
			}
		}
	} else if(_change == ArcadeGameChange::Sf2m8) {
		vector<uint8_t>& extra = _roms->GetRegion(ArcadeRegion::ExtraGraphics);
		static constexpr uint32_t offsets[8] = { 0x000000, 0x100000, 0x000001, 0x100001, 0x080000, 0x180000, 0x080001, 0x180001 };
		uint32_t target = 0x480000;
		for(uint32_t i = 0x20000; i < 0x80000; i += 2) {
			for(uint32_t offset : offsets) {
				graphics[target++] = extra[i | offset];
			}
		}
	}
}

void Cps1Board::PowerOn()
{
	_lineStartClock = 0;
	_scanline = VBlankLine;
	UpdateNextEventClock();
}

void Cps1Board::UpdateIrq()
{
	_cpu->SetInterruptLevel((_rasterIrq ? 4 : 0) | (_vblankIrq ? 2 : 0));
}

void Cps1Board::AcknowledgeInterrupt(uint8_t level)
{
	_vblankIrq = false;
	_rasterIrq = false;
	UpdateIrq();
}

void Cps1Board::UpdateNextEventClock()
{
	if(_clockChip) {
		//This board needs to do something for each line
		_nextEventClock = std::min(_lineStartClock + _clocksPerLine, _rasterIrqClock);
	} else {
		_nextEventClock = _lineStartClock + (uint64_t)_clocksPerLine * LineCount;
	}
}

void Cps1Board::ProcessEvents(uint64_t clock)
{
	while(clock >= _nextEventClock) {
		if(_rasterIrqClock <= _nextEventClock) {
			_rasterIrqClock = UINT64_MAX;
			_rasterIrq = true;
			UpdateIrq();

			//The next lines are drawn with the values that the interrupt writes
			_video->DrawLines(_scanline + 1);
		} else if(_clockChip) {
			_lineStartClock += _clocksPerLine;
			_scanline = (_scanline + 1) % LineCount;
			StartLine();
		} else {
			_lineStartClock += (uint64_t)_clocksPerLine * LineCount;
			_vblankIrq = true;
			UpdateIrq();
			_video->EndFrame();
		}
		UpdateNextEventClock();
	}
}

uint32_t Cps1Board::GetScanline()
{
	return _clockChip ? _scanline : (uint32_t)((VBlankLine + (_cpu->GetCycleCount() - _lineStartClock) / _clocksPerLine) % LineCount);
}

void Cps1Board::StartLine()
{
	bool rasterIrq = false;
	for(int i = 0; i < 2; i++) {
		_rasterCounters[i] = _scanline == 0 ? _rasterReload[i] : ((_rasterCounters[i] - 1) & 0x1FF);
		rasterIrq |= _rasterCounters[i] == 0;
	}

	//The third counter is the position in the line, in steps of 2 pixels
	_rasterCounters[2] = _rasterReload[2];
	if(rasterIrq) {
		_rasterIrqClock = _lineStartClock + (uint64_t)_rasterCounters[2] * 2 * _clockRate / PixelClock;
	}

	if(_scanline == VBlankLine) {
		_vblankIrq = true;
		UpdateIrq();
		_video->EndFrame();
	}
}

uint64_t Cps1Board::GetSoundClock(uint64_t clock)
{
	//Without an overflow after many hours
	return (clock / _clockRate) * _soundClockRate + (clock % _clockRate) * _soundClockRate / _clockRate;
}

//Runs the sound processor until the current time
void Cps1Board::RunSound()
{
	uint64_t target = GetSoundClock(_cpu->GetCycleCount());
	while(_soundCpu->GetClock() < target) {
		if(_soundCpu->GetClock() >= _sound->GetNextEventClock()) {
			_sound->Run(_soundCpu->GetClock());
		}
		_soundCpu->RunInstruction();
	}
}

void Cps1Board::EndFrame()
{
	RunSound();
	_sound->Run(_soundCpu->GetClock());
	_sound->PlayQueuedAudio();
	if(_clockChip) {
		_clockChip->Run(_cpu->GetCycleCount());
	}
}

uint16_t Cps1Board::ReadPort(ArcadePort port)
{
	return _console->GetArcadeControlManager()->ReadPort(port);
}

uint16_t Cps1Board::ReadSwitches(uint32_t index)
{
	static constexpr ArcadePort ports[4] = { ArcadePort::In0, ArcadePort::DswA, ArcadePort::DswB, ArcadePort::DswC };
	uint16_t value = ReadPort(ports[index & 0x03]);
	return (value << 8) | (_switchesOnBothHalves ? value : 0xFF);
}

//Protections of some copies: a chip answers instead of the ROM
uint16_t Cps1Board::ReadProtection(uint32_t addr, uint16_t value)
{
	switch(_change) {
		case ArcadeGameChange::Sf2rb:
		case ArcadeGameChange::Sf2rb2:
			if(addr >= 0x200000 && addr < 0x300000) {
				switch(addr) {
					case 0x201200: return _change == ArcadeGameChange::Sf2rb ? 0x0002 : 0x0000;
					case 0x281200: return 0x0040;
					default: return 0;
				}
			}
			break;

		case ArcadeGameChange::Sf2dongb:
			if(addr >= 0x180000 && addr < 0x200000) {
				return addr == 0x180000 || addr == 0x1F7040 ? 0x0210 : 0;
			}
			break;

		default: break;
	}
	return value;
}

uint8_t* Cps1Board::GetExtraRam(uint32_t addr)
{
	if(_extraRam) {
		if(addr >= 0xE00000 && addr < 0xF00000) {
			return _extraRam + (addr - 0xE00000);
		} else if(addr >= 0xFEFF00 && addr < 0xFF0000) {
			return _extraRam + 0x100000 + (addr - 0xFEFF00);
		}
	}
	return nullptr;
}

uint16_t Cps1Board::Read(uint32_t addr, uint16_t mask)
{
	if(addr < ProgramSize) {
		uint16_t value = ReadWord(_program, addr);
		return _hasProtection ? ReadProtection(addr, value) : value;
	} else if(addr >= 0xFF0000) {
		uint16_t value = ReadWord(_workRam, addr & 0xFFFF);
		if(_clockChip) {
			//The clock chip has the lower half of each word
			value = (value & 0xFF00) | _clockChip->Read((addr & 0xFFFF) >> 1);
		}
		return value;
	} else if(addr >= 0x900000 && addr < 0x900000 + Cps1Video::VideoRamSize) {
		return ReadWord(_videoRam, addr - 0x900000);
	}
	return ReadRegister(addr, mask, false);
}

uint16_t Cps1Board::Peek(uint32_t addr)
{
	if(addr >= ProgramSize && addr < 0xFF0000 && (addr < 0x900000 || addr >= 0x900000 + Cps1Video::VideoRamSize)) {
		return ReadRegister(addr, 0xFFFF, true);
	}
	return Read(addr, 0xFFFF);
}

uint16_t Cps1Board::ReadRegister(uint32_t addr, uint16_t mask, bool peek)
{
	if(addr >= 0x800000 && addr < 0x800200) {
		uint32_t offset = addr & 0x1FF;
		if(_map == AddressMap::Sf2m3) {
			if(offset == 0x010) {
				return ReadPort(ArcadePort::In1);
			} else if(offset >= 0x028 && offset < 0x030) {
				return ReadSwitches((offset - 0x028) >> 1);
			} else if(offset >= 0x140 && offset < 0x180) {
				return ReadChipB(offset - 0x140);
			} else if(offset == 0x186) {
				uint16_t value = ReadPort(ArcadePort::In2);
				return (value << 8) | value;
			}
			return 0;
		}

		if(offset < 0x008) {
			return ReadPort(ArcadePort::In1);
		} else if(offset >= 0x018 && offset < 0x020) {
			return ReadSwitches((offset - 0x018) >> 1);
		} else if(offset >= 0x140 && offset < 0x180 && _change != ArcadeGameChange::Sf2ee) {
			if(offset == 0x17A) {
				if(_type == ArcadeBoardType::Cps1Eeprom16) {
					return _eeprom->GetOutput(_cpu->GetCycleCount()) ? 1 : 0;
				} else if(_change == ArcadeGameChange::Pang3b4) {
					//The program still looks for the EEPROM here, but this copy doesn't have it
					return 0;
				}
			}
			return ReadChipB(offset - 0x140);
		} else if(offset >= 0x1C0 && (_change == ArcadeGameChange::Sf2ee || _change == ArcadeGameChange::Sf2thndr)) {
			return ReadChipB(offset - 0x1C0);
		} else if(_type == ArcadeBoardType::Cps1Dials && offset >= 0x052 && offset < 0x05E) {
			//Position of the dials since the last reset (12 bits)
			int dial = offset >= 0x05A ? 1 : 0;
			uint32_t half = (offset - (dial ? 0x05A : 0x052)) >> 1;
			if(half < 2) {
				uint16_t position = (_console->GetArcadeControlManager()->GetDialPosition(dial) - _dialStart[dial]) & 0xFFF;
				return half ? (position >> 8) : (position & 0xFF);
			}
		}
		return 0;
	}

	if(_map == AddressMap::QSound) {
		if(addr >= 0xF00000 && addr < 0xF10000) {
			return _rawSoundProgram.empty() ? 0 : (0xFF00 | _rawSoundProgram[(addr & 0xFFFF) >> 1]);
		} else if((addr >= 0xF18000 && addr < 0xF1A000) || (addr >= 0xF1E000 && addr < 0xF20000)) {
			if(!peek) {
				RunSound();
			}
			return 0xFF00 | _sharedRam[((addr & 0x1FFF) >> 1) + (addr >= 0xF1E000 ? 0x1000 : 0)];
		}
		switch(addr) {
			case 0xF1C000: return ReadPort(ArcadePort::In2);
			case 0xF1C002: return ReadPort(ArcadePort::In3);
			case 0xF1C006: return _eeprom->GetOutput(_cpu->GetCycleCount()) ? 1 : 0;
		}
	} else if(_map == AddressMap::Sf2m10) {
		uint8_t* extraRam = GetExtraRam(addr);
		if(extraRam) {
			return ReadWord(extraRam, 0);
		} else if(addr == 0xF1C000) {
			uint16_t value = ReadPort(ArcadePort::In2);
			return (value << 8) | value;
		}
	}

	switch(_change) {
		case ArcadeGameChange::Dinohunt:
			if(addr >= 0xF18000 && addr < 0xF1A000) {
				return 0xFF;
			} else if(addr == 0xFC0000) {
				return ReadPort(ArcadePort::In2);
			}
			break;

		case ArcadeGameChange::Pang3b4:
			if(addr == 0x57A2B0) {
				if((_protectionValue & 0xFF) <= 7) {
					return (_protectionValue & 0xFF) + 0x20;
				}
				return _protectionValue == 0x17 ? 0x7321 : 0xFFFF;
			}
			break;

		case ArcadeGameChange::Sf2ceblp:
			if(addr == 0x57A2B0) {
				return _protectionValue == 0 ? 0x1992 : (_protectionValue == 4 ? 0x0408 : 0xFFFF);
			}
			break;

		default: break;
	}
	return 0;
}

uint16_t Cps1Board::ReadChipB(uint32_t addr)
{
	uint16_t* regs = _video->GetRegistersB();
	int32_t address = (int32_t)addr;
	if(address == _chipB->IdAddress) {
		return _chipB->IdValue;
	} else if(address == _chipB->ResultLow) {
		return (uint16_t)(regs[_chipB->Factor1 / 2] * regs[_chipB->Factor2 / 2]);
	} else if(address == _chipB->ResultHigh) {
		return (uint16_t)(((uint32_t)regs[_chipB->Factor1 / 2] * regs[_chipB->Factor2 / 2]) >> 16);
	} else if(_config->In2Address && addr == _config->In2Address) {
		return ReadPort(ArcadePort::In2);
	} else if(_config->In3Address && addr == _config->In3Address) {
		return ReadPort(ArcadePort::In3);
	}

	if(_clockChip) {
		if(addr == 0x0E) {
			uint32_t position = (uint32_t)((uint64_t)GetCycle() * PixelClock / _clockRate / 2);
			return (((_rasterCounters[2] - position) << 1) & 0x1FE) | (regs[0x0E / 2] & 0x01);
		} else if(addr == 0x10 || addr == 0x12) {
			return _rasterCounters[(addr >> 1) & 0x01] & 0x1FF;
		}
	}
	return 0xFFFF;
}

void Cps1Board::Write(uint32_t addr, uint16_t value, uint16_t mask)
{
	if(addr >= 0xFF0000) {
		WriteWord(_workRam, addr & 0xFFFF, value, mask);
		if(_clockChip && (mask & 0xFF)) {
			_clockChip->Write((addr & 0xFFFF) >> 1, (uint8_t)value);
		}
	} else if(addr >= 0x900000 && addr < 0x900000 + Cps1Video::VideoRamSize) {
		WriteWord(_videoRam, addr - 0x900000, value, mask);
	} else {
		WriteRegister(addr, value, mask);
	}
}

void Cps1Board::WriteRegister(uint32_t addr, uint16_t value, uint16_t mask)
{
	if(addr >= 0x800000 && addr < 0x800200) {
		uint32_t offset = addr & 0x1FF;
		uint32_t soundOffset = _map == AddressMap::Sf2m3 ? 0x190 : 0x180;
		if(offset >= 0x100 && offset < 0x140) {
			WriteChipA((offset - 0x100) >> 1, value, mask);
		} else if(offset >= 0x140 && offset < 0x180) {
			if(offset == 0x17A && (_type == ArcadeBoardType::Cps1Eeprom16 || _change == ArcadeGameChange::Pang3b4)) {
				if(_eeprom && (mask & 0xFF)) {
					_eeprom->SetPins(value & 0x80, value & 0x40, value & 0x01, _cpu->GetCycleCount());
				}
			} else if(_change != ArcadeGameChange::Sf2ee) {
				WriteChipB((offset - 0x140) >> 1, value, mask);
			}
		} else if(offset >= soundOffset && offset < soundOffset + 8) {
			RunSound();
			_soundCommand = (mask & 0xFF) ? (uint8_t)value : (value >> 8);
		} else if(offset >= soundOffset + 8 && offset < soundOffset + 16) {
			if(mask & 0xFF) {
				RunSound();
				_soundFade = (uint8_t)value;
			}
		} else if(offset >= 0x1C0 && (_change == ArcadeGameChange::Sf2ee || _change == ArcadeGameChange::Sf2thndr)) {
			WriteChipB((offset - 0x1C0) >> 1, value, mask);
		} else if(_map == AddressMap::Sf2m3 && offset >= 0x1A0 && offset < 0x1C4) {
			//This board has copies of the registers
			WriteChipA((offset - 0x1A0) >> 1, value, mask);
		} else if(_map == AddressMap::Sf2m3 && offset == 0x1C4) {
			WriteChipB(0x0A, value, 0xFFFF);
		} else if(_map == AddressMap::Sf2m10 && offset >= 0x1A2 && offset < 0x1B4) {
			WriteChipA((offset - 0x1A2) >> 1, value, mask);
		} else if(_type == ArcadeBoardType::Cps1Dials && (offset == 0x040 || offset == 0x048) && (mask & 0xFF)) {
			int dial = offset == 0x048 ? 1 : 0;
			_dialStart[dial] = _console->GetArcadeControlManager()->GetDialPosition(dial);
		}
		return;
	}

	if(_map == AddressMap::QSound) {
		if((addr >= 0xF18000 && addr < 0xF1A000) || (addr >= 0xF1E000 && addr < 0xF20000)) {
			if(mask & 0xFF) {
				RunSound();
				_sharedRam[((addr & 0x1FFF) >> 1) + (addr >= 0xF1E000 ? 0x1000 : 0)] = (uint8_t)value;
			}
		} else if(addr == 0xF1C006 && (mask & 0xFF)) {
			_eeprom->SetPins(value & 0x80, value & 0x40, value & 0x01, _cpu->GetCycleCount());
		}
	} else if(_map == AddressMap::Sf2m10) {
		uint8_t* extraRam = GetExtraRam(addr);
		if(extraRam) {
			WriteWord(extraRam, 0, value, mask);
		}
	}

	if(addr == 0x5762B0 && (_change == ArcadeGameChange::Pang3b4 || _change == ArcadeGameChange::Sf2ceblp)) {
		_protectionValue = value;
	}
}

void Cps1Board::WriteChipA(uint32_t index, uint16_t value, uint16_t mask)
{
	if(_type == ArcadeBoardType::Cps1Varthb2) {
		//This copy ignores the addresses that the game writes
		switch(index) {
			case Cps1Video::SpriteBase: value = 0x9100; break;
			case Cps1Video::Layer1Base: value = 0x90C0; break;
			case Cps1Video::Layer2Base: value = 0x9040; break;
			case Cps1Video::Layer3Base: value = 0x9080; break;
			case Cps1Video::PaletteBase: _video->GetRegistersA()[index] = 0x9000; return;
			default: break;
		}
		mask = 0xFFFF;
	}
	_video->WriteRegisterA(index, value, mask);
}

void Cps1Board::WriteChipB(uint32_t index, uint16_t value, uint16_t mask)
{
	uint16_t& reg = _video->GetRegistersB()[index];
	reg = (reg & ~mask) | (value & mask);

	if(_clockChip) {
		if(index == 0x0E / 2) {
			_rasterReload[2] = (reg >> 1) & 0xFF;
		} else if(index == 0x10 / 2 || index == 0x12 / 2) {
			int counter = index & 0x01;
			_rasterReload[counter] = reg & 0x1FF;
			if(reg & 0x8000) {
				_rasterCounters[counter] = _rasterReload[counter];
			}
		}
	}
}

uint8_t Cps1Board::ReadSound(uint16_t addr, bool peek)
{
	if(addr < 0xC000) {
		return _soundProgram[0x10000 + _soundBank * 0x4000 + (addr & 0x3FFF)];
	}

	uint64_t clock = _soundCpu->GetClock();
	if(_qsound) {
		if(addr < 0xD000) {
			return _sharedRam[addr & 0xFFF];
		} else if(addr >= 0xF000) {
			return _sharedRam[0x1000 | (addr & 0xFFF)];
		} else if(addr == 0xD007) {
			return peek ? 0x80 : _qsound->Read(clock);
		}
		return 0;
	}

	if(addr >= 0xD000 && addr < 0xD800) {
		return _soundRam[addr & 0x7FF];
	}
	switch(addr) {
		case 0xF000:
		case 0xF001: return peek ? 0 : _soundChips->ReadYm(addr & 0x01, clock);
		case 0xF002: return peek ? 0xF0 : _soundChips->ReadOki(clock);
		case 0xF008: return _soundCommand;
		case 0xF00A: return _soundFade;
	}
	return 0;
}

uint8_t Cps1Board::SoundPeek(uint16_t addr)
{
	return addr < 0x8000 ? _soundProgram[addr] : ReadSound(addr, true);
}

void Cps1Board::SoundWrite(uint16_t addr, uint8_t value)
{
	uint64_t clock = _soundCpu->GetClock();
	if(_qsound) {
		if(addr >= 0xC000 && addr < 0xD000) {
			_sharedRam[addr & 0xFFF] = value;
		} else if(addr >= 0xF000) {
			_sharedRam[0x1000 | (addr & 0xFFF)] = value;
		} else if(addr >= 0xD000 && addr <= 0xD002) {
			_qsound->Write(addr & 0x03, value, clock);
		} else if(addr == 0xD003) {
			uint8_t bank = value & 0x0F;
			_soundBank = bank < _soundBankCount ? bank : 0;
		}
		return;
	}

	if(addr >= 0xD000 && addr < 0xD800) {
		_soundRam[addr & 0x7FF] = value;
		return;
	}
	switch(addr) {
		case 0xF000:
		case 0xF001: _soundChips->WriteYm(addr & 0x01, value, clock); break;
		case 0xF002: _soundChips->WriteOki(value, clock); break;
		case 0xF004: _soundBank = value & 0x01; break;
		case 0xF006: _soundChips->SetOkiHighRate(value & 0x01, clock); break;
	}
}

void Cps1Board::SoundInterruptAccepted()
{
	if(_qsound) {
		_soundCpu->SetIrq(false);
	}
}

uint16_t* Cps1Board::GetFrameBuffer()
{
	return _video->GetFrameBuffer();
}

uint32_t Cps1Board::GetFrameCount()
{
	return _video->GetFrameCount();
}

uint32_t Cps1Board::GetWidth()
{
	return Cps1Video::Width;
}

uint32_t Cps1Board::GetHeight()
{
	return Cps1Video::Height;
}

uint32_t Cps1Board::GetCycle()
{
	return (uint32_t)((_cpu->GetCycleCount() - _lineStartClock) % _clocksPerLine);
}

void Cps1Board::LoadBattery()
{
	if(_eeprom) {
		_emu->GetBatteryManager()->LoadBattery(".sav", _eeprom->GetData(), ArcadeEeprom::Size);
	} else if(_clockChip) {
		_emu->GetBatteryManager()->LoadBattery(".sav", _clockChip->GetData(), ArcadeClockChip::Size);
	}
}

void Cps1Board::SaveBattery()
{
	if(_eeprom) {
		_emu->GetBatteryManager()->SaveBattery(".sav", _eeprom->GetData(), ArcadeEeprom::Size);
	} else if(_clockChip) {
		_emu->GetBatteryManager()->SaveBattery(".sav", _clockChip->GetData(), ArcadeClockChip::Size);
	}
}

AddressInfo Cps1Board::GetAbsoluteAddress(uint32_t addr)
{
	addr &= 0xFFFFFF;
	if(addr < _programSize) {
		return { (int32_t)addr, MemoryType::ArcadePrgRom };
	} else if(addr >= 0xFF0000) {
		return { (int32_t)(addr & 0xFFFF), MemoryType::ArcadeWorkRam };
	} else if(addr >= 0x900000 && addr < 0x900000 + Cps1Video::VideoRamSize) {
		return { (int32_t)(addr - 0x900000), MemoryType::ArcadeVideoRam };
	} else if(_sharedRam && (addr & 0x01) && ((addr >= 0xF18000 && addr < 0xF1A000) || (addr >= 0xF1E000 && addr < 0xF20000))) {
		return { (int32_t)(((addr & 0x1FFF) >> 1) + (addr >= 0xF1E000 ? 0x1000 : 0)), MemoryType::ArcadeSharedRam };
	}
	return { -1, MemoryType::None };
}

int32_t Cps1Board::GetRelativeAddress(AddressInfo& absAddress)
{
	switch(absAddress.Type) {
		case MemoryType::ArcadePrgRom: return absAddress.Address;
		case MemoryType::ArcadeWorkRam: return 0xFF0000 + absAddress.Address;
		case MemoryType::ArcadeVideoRam: return 0x900000 + absAddress.Address;
		case MemoryType::ArcadeSharedRam: return (absAddress.Address >= 0x1000 ? 0xF1E001 : 0xF18001) + (absAddress.Address & 0xFFF) * 2;
		default: return -1;
	}
}

AddressInfo Cps1Board::GetSoundAbsoluteAddress(uint16_t addr)
{
	if(addr < 0x8000) {
		return { addr, MemoryType::ArcadeZ80Rom };
	} else if(addr < 0xC000) {
		return { 0x10000 + _soundBank * 0x4000 + (addr & 0x3FFF), MemoryType::ArcadeZ80Rom };
	} else if(_sharedRam) {
		if(addr < 0xD000) {
			return { addr & 0xFFF, MemoryType::ArcadeSharedRam };
		} else if(addr >= 0xF000) {
			return { 0x1000 | (addr & 0xFFF), MemoryType::ArcadeSharedRam };
		}
	} else if(addr >= 0xD000 && addr < 0xD800) {
		return { addr & 0x7FF, MemoryType::ArcadeZ80Ram };
	}
	return { -1, MemoryType::None };
}

int32_t Cps1Board::GetSoundRelativeAddress(AddressInfo& absAddress)
{
	switch(absAddress.Type) {
		case MemoryType::ArcadeZ80Rom:
			if(absAddress.Address < 0x8000) {
				return absAddress.Address;
			} else if(absAddress.Address >= 0x10000 && (absAddress.Address - 0x10000) / 0x4000 == _soundBank) {
				return 0x8000 | (absAddress.Address & 0x3FFF);
			}
			return -1;

		case MemoryType::ArcadeZ80Ram: return 0xD000 + absAddress.Address;
		case MemoryType::ArcadeSharedRam: return (absAddress.Address >= 0x1000 ? 0xF000 : 0xC000) + (absAddress.Address & 0xFFF);
		default: return -1;
	}
}

void Cps1Board::DebugWrite(uint32_t addr, uint8_t value)
{
	addr &= 0xFFFFFF;
	if(addr < ProgramSize) {
		_program[addr] = value;
	} else {
		Write(addr & ~0x01, (value << 8) | value, (addr & 0x01) ? 0x00FF : 0xFF00);
	}
}

void Cps1Board::DebugSoundWrite(uint16_t addr, uint8_t value)
{
	AddressInfo info = GetSoundAbsoluteAddress(addr);
	if(info.Type == MemoryType::ArcadeZ80Rom) {
		_soundProgram[info.Address] = value;
	} else {
		SoundWrite(addr, value);
	}
}

void Cps1Board::GetState(ArcadeState& state)
{
	state.Video.FrameCount = _video->GetFrameCount();
	state.Video.Scanline = (uint16_t)GetScanline();
	state.Video.Cycle = (uint16_t)GetCycle();
	memcpy(state.Video.RegistersA, _video->GetRegistersA(), sizeof(state.Video.RegistersA));
	memcpy(state.Video.RegistersB, _video->GetRegistersB(), sizeof(state.Video.RegistersB));
}

void Cps1Board::Serialize(Serializer& s)
{
	SV(_video);
	if(_soundChips) {
		SV(*_soundChips);
	} else {
		SV(*_qsound);
	}
	if(_eeprom) {
		SV(_eeprom);
	}
	if(_clockChip) {
		SV(_clockChip);
	}

	SVArray(_workRam, WorkRamSize);
	if(_soundRam) {
		SVArray(_soundRam, SoundRamSize);
	}
	if(_sharedRam) {
		SVArray(_sharedRam, SharedRamSize);
	}
	if(_extraRam) {
		SVArray(_extraRam, ExtraRamSize);
	}

	SV(_lineStartClock);
	SV(_scanline);
	SV(_vblankIrq);
	SV(_rasterIrq);
	SV(_rasterIrqClock);
	SVArray(_rasterCounters, 3);
	SVArray(_rasterReload, 3);
	SV(_soundCommand);
	SV(_soundFade);
	SV(_soundBank);
	SV(_protectionValue);
	SVArray(_dialStart, 2);
	SV(_nextEventClock);
}
