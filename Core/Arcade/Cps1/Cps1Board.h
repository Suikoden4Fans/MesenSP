// license:BSD-3-Clause
// copyright-holders:Paul Leaman
//
//The addresses and the differences of each game are the ones of MAME's driver (src/mame/capcom/cps1.cpp).
#pragma once
#include "pch.h"
#include "Arcade/ArcadeBoard.h"
#include "Arcade/ArcadeRomLoader.h"
#include "Arcade/Cps1/Cps1GameConfig.h"

class Emulator;
class ArcadeConsole;
class ArcadeClockChip;
class ArcadeEeprom;
class ArcadeM68k;
class ArcadeSoundChip;
class ArcadeZ80;
class Cps1SoundChips;
class Cps1Video;
class QSoundChip;

//Capcom's CP System (1988): a 68000 for the game, a Z80 for the sound, and two own chips for the picture
class Cps1Board final : public ArcadeBoard
{
public:
	static constexpr uint32_t WorkRamSize = 0x10000;
	static constexpr uint32_t SoundRamSize = 0x800;
	static constexpr uint32_t SharedRamSize = 0x2000;

private:
	static constexpr uint32_t PixelClock = 8000000;
	static constexpr uint32_t PixelsPerLine = 512;
	static constexpr uint32_t LineCount = 262;
	static constexpr uint32_t VBlankLine = 240;
	static constexpr uint32_t ProgramSize = 0x400000;
	static constexpr uint32_t ExtraRamSize = 0x100100;

	//Where the registers are
	enum class AddressMap
	{
		Normal,
		QSound,
		Sf2m3,
		Sf2m10
	};

	Emulator* _emu = nullptr;
	ArcadeConsole* _console = nullptr;
	ArcadeM68k* _cpu = nullptr;
	ArcadeZ80* _soundCpu = nullptr;
	unique_ptr<ArcadeRomSet> _roms;

	ArcadeBoardType _type = ArcadeBoardType::Cps1;
	ArcadeGameChange _change = ArcadeGameChange::None;
	AddressMap _map = AddressMap::Normal;
	const Cps1GameConfig* _config = nullptr;
	const Cps1ChipB* _chipB = nullptr;

	unique_ptr<Cps1Video> _video;
	unique_ptr<ArcadeSoundChip> _sound;
	Cps1SoundChips* _soundChips = nullptr;
	QSoundChip* _qsound = nullptr;
	unique_ptr<ArcadeEeprom> _eeprom;
	unique_ptr<ArcadeClockChip> _clockChip;

	uint8_t* _program = nullptr;
	uint32_t _programSize = 0; //What the ROMs of the game use, for the debugger
	uint8_t* _soundProgram = nullptr;
	uint8_t* _soundOpCodes = nullptr; //The first 32 KB, as instructions (the program of some games is encrypted)
	uint8_t* _videoRam = nullptr;
	uint8_t* _workRam = nullptr;
	uint8_t* _soundRam = nullptr;
	uint8_t* _sharedRam = nullptr;
	uint8_t* _extraRam = nullptr;
	vector<uint8_t> _soundInstructions; //Decrypted
	vector<uint8_t> _rawSoundProgram; //Encrypted: the protection of Slam Masters reads it

	uint32_t _clockRate = 0;
	uint32_t _clocksPerLine = 0;
	uint32_t _soundClockRate = 0;
	uint32_t _soundBankCount = 0;
	bool _hasProtection = false; //Something else answers at some addresses of the program
	bool _switchesOnBothHalves = false;

	uint64_t _lineStartClock = 0; //Start of the vertical blank, or of the current line (for the board with interrupts for a line)
	uint16_t _scanline = VBlankLine; //Only for this board

	bool _vblankIrq = false;
	bool _rasterIrq = false;
	uint64_t _rasterIrqClock = UINT64_MAX;
	uint16_t _rasterCounters[3] = {};
	uint16_t _rasterReload[3] = {};

	uint8_t _soundCommand = 0;
	uint8_t _soundFade = 0;
	uint8_t _soundBank = 0;
	uint16_t _protectionValue = 0;
	uint16_t _dialStart[2] = {};

	__forceinline static uint16_t ReadWord(uint8_t* memory, uint32_t addr) { return (memory[addr] << 8) | memory[addr + 1]; }

	__forceinline static void WriteWord(uint8_t* memory, uint32_t addr, uint16_t value, uint16_t mask)
	{
		if(mask & 0xFF00) {
			memory[addr] = value >> 8;
		}
		if(mask & 0x00FF) {
			memory[addr + 1] = (uint8_t)value;
		}
	}

	void DecodeGraphics();
	void DecryptPang3();

	void UpdateIrq();
	void ProcessEvents(uint64_t clock) override;
	void StartLine();
	void UpdateNextEventClock();

	void RunSound();
	uint64_t GetSoundClock(uint64_t clock);

	uint16_t ReadPort(ArcadePort port);
	uint16_t ReadSwitches(uint32_t index);
	uint16_t ReadProtection(uint32_t addr, uint16_t value);
	uint16_t ReadRegister(uint32_t addr, uint16_t mask, bool peek);
	void WriteRegister(uint32_t addr, uint16_t value, uint16_t mask);
	uint16_t ReadChipB(uint32_t addr);
	void WriteChipA(uint32_t index, uint16_t value, uint16_t mask);
	void WriteChipB(uint32_t index, uint16_t value, uint16_t mask);
	uint8_t* GetExtraRam(uint32_t addr);

	uint8_t ReadSound(uint16_t addr, bool peek);

public:
	Cps1Board(Emulator* emu, ArcadeConsole* console, ArcadeM68k* cpu, ArcadeZ80* soundCpu, unique_ptr<ArcadeRomSet>& roms);
	~Cps1Board();

	void PowerOn() override;

	uint32_t GetClockRate() override { return _clockRate; }
	uint32_t GetSoundClockRate() override { return _soundClockRate; }
	double GetFps() override { return (double)PixelClock / (PixelsPerLine * LineCount); }

	uint16_t Read(uint32_t addr, uint16_t mask) override;
	void Write(uint32_t addr, uint16_t value, uint16_t mask) override;
	uint16_t Peek(uint32_t addr) override;
	void AcknowledgeInterrupt(uint8_t level) override;
	void EndFrame() override;

	uint8_t SoundRead(uint16_t addr) override { return addr < 0x8000 ? _soundProgram[addr] : ReadSound(addr, false); }
	uint8_t SoundReadOpCode(uint16_t addr) override { return addr < 0x8000 ? _soundOpCodes[addr] : ReadSound(addr, false); }
	void SoundWrite(uint16_t addr, uint8_t value) override;
	uint8_t SoundPeek(uint16_t addr) override;
	uint8_t SoundPeekOpCode(uint16_t addr) override { return addr < 0x8000 ? _soundOpCodes[addr] : SoundPeek(addr); }
	void SoundInterruptAccepted() override;

	uint16_t* GetFrameBuffer() override;
	uint32_t GetFrameCount() override;
	uint32_t GetWidth() override;
	uint32_t GetHeight() override;
	uint32_t GetScanline() override;
	uint32_t GetCycle() override;
	uint32_t GetScanlineCount() override { return LineCount; }
	uint32_t GetCyclesPerScanline() override { return _clocksPerLine; }
	uint32_t GetFirstScanline() override { return 0; }

	void LoadBattery() override;
	void SaveBattery() override;

	AddressInfo GetAbsoluteAddress(uint32_t addr) override;
	AddressInfo GetSoundAbsoluteAddress(uint16_t addr) override;
	int32_t GetRelativeAddress(AddressInfo& absAddress) override;
	int32_t GetSoundRelativeAddress(AddressInfo& absAddress) override;
	void DebugWrite(uint32_t addr, uint8_t value) override;
	void DebugSoundWrite(uint16_t addr, uint8_t value) override;
	void GetState(ArcadeState& state) override;

	Cps1SoundChips* GetSoundChips() { return _soundChips; }
	QSoundChip* GetQSound() { return _qsound; }

	void Serialize(Serializer& s) override;
};
