// check.cpp - The debugger of the Mega Drive (68000 and Z80), used like the application's windows do (mise run test:md-debugger)
//
// md-debugger-check tests/MD/debugger/debug.md
//   Steps, call stack, breakpoints, steps by line and by frame, changed registers and programs, save states, steps back, trace logger,
//   disassembly and scripts: see tools/debugger-check/m68k-z80.h. The program is made by tests/Arcade/build.sh.

#include "pch.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
#include <thread>
#include <unistd.h>
#define private public
#define protected public
#include "Shared/Emulator.h"
#include "Debugger/Breakpoint.h"
#include "MD/MdVdp.h"
#undef private
#undef protected
#include "MD/MdConsole.h"
#include "MD/MdM68k.h"
#include "MD/MdTypes.h"
#include "MD/MdZ80.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/IDebugger.h"
#include "Debugger/MemoryDumper.h"
#include "SMS/SmsTypes.h"
#include "Shared/EmuSettings.h"
#include "Shared/EventType.h"
#include "Shared/KeyManager.h"
#include "Shared/SaveStateManager.h"
#include "Utilities/CRC32.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/VirtualFile.h"

namespace fs = std::filesystem;

static uint32_t UpdateChecksum(uint32_t checksum, void* data, size_t size)
{
	return CRC32::GetCRC((uint8_t*)data, size) * 31 + checksum * 0x01000193;
}

#include "tools/debugger-check/m68k-z80.h"

static int _failures = 0;

static void CheckMegaDrive(string rom)
{
	Emulator emu;
	EmuSettings* settings = emu.GetSettings();
	settings->SetFlag(EmulationFlags::TestMode);
	settings->SetFlag(EmulationFlags::MaximumSpeed);
	settings->GetPreferences().RewindBufferSize = 0;
	settings->GetPreferences().AutoSaveStateDelay = 0;
	emu.Initialize(false);
	KeyManager::SetSettings(settings);

	if(!emu.LoadRom(VirtualFile(rom), VirtualFile(), true) || emu.GetConsoleType() != ConsoleType::Md) {
		std::cout << "FAIL " << rom << " isn't loaded\n";
		_failures++;
		emu.Release();
		return;
	}

	MdConsole* console = (MdConsole*)emu.GetConsoleUnsafe();
	DebuggerTarget target = {};
	target.Name = "Mega Drive";
	target.Emu = &emu;
	target.Main = CpuType::MdM68k;
	target.Sound = CpuType::MdZ80;
	target.MainMemory = MemoryType::MdMemory;
	target.WorkRam = MemoryType::MdWorkRam;
	target.ProgramRom = MemoryType::MdPrgRom;
	target.SoundMemory = MemoryType::MdZ80Memory;
	target.SoundProgram = MemoryType::MdZ80Ram;
	target.SoundRam = MemoryType::MdZ80Ram;
	target.OtherRam = { MemoryType::MdVideoRam, MemoryType::MdPaletteRam };
	target.SoundVariables = 0x1000;
	target.SoundRamOffset = 0x1000;
	target.SoundCommand = 0x1F00;
	target.GraphicsAddress = 0xFF9008;
	target.SwitchesAddress = 0xA10002;
	target.CommandAddress = 0xA01F00;
	target.ClocksPerLine = MdTiming::ClocksPerLine / MdTiming::M68kDivider;
	target.ClocksPerFrame = MdTiming::ClocksPerLine * MdTiming::NtscLines / MdTiming::M68kDivider;
	target.LineCount = MdTiming::NtscLines;
	target.PositionsPerClock = MdTiming::M68kDivider;
	target.ScriptCpuNames[0] = "mdM68k";
	target.ScriptCpuNames[1] = "mdZ80";
	target.ScriptMemoryNames[0] = "mdMemory";
	target.ScriptMemoryNames[1] = "mdZ80Memory";
	target.ScriptMemoryNames[2] = "mdWorkRam";
	target.ScriptRegister = "m68k.d[4]";
	target.ScreenSize = "320x224";
	target.GetState = [=]() { return console->GetM68k()->GetState(); };
	target.GetSoundState = [=]() { return console->GetZ80()->GetState(); };
	target.GetSoundClock = [=]() { return console->GetZ80()->GetCycleCount(); };
	target.GetVideoPosition = [=](uint32_t& line, uint32_t& cycle, uint32_t& frame) {
		MdVdpState vdp = console->GetVdp()->GetState();
		line = vdp.Scanline;
		cycle = (uint32_t)(console->GetMasterClock() - console->GetVdp()->_lineStartClock); //(HClock is calculated when the picture chip runs)
		frame = vdp.FrameCount;
	};
	target.OpenWindows = [&](bool isOpen) {
		settings->SetDebuggerFlag(DebuggerFlags::MdM68kDebuggerEnabled, isOpen);
		settings->SetDebuggerFlag(DebuggerFlags::MdZ80DebuggerEnabled, isOpen);
	};
	DebuggerChecker(target, [](string name, bool passed) {
		std::cout << (passed ? "ok   " : "FAIL ") << name << "\n"
					 << std::flush;
		_failures += passed ? 0 : 1;
	}).Run();
	emu.Release();
}

int main(int argc, char** argv)
{
	if(argc < 2) {
		std::cerr << "md-debugger-check tests/MD/debugger/debug.md\n";
		return 2;
	}
	fs::path home = fs::temp_directory_path() / ("md-debugger-check-" + std::to_string(getpid()));
	fs::create_directories(home);
	FolderUtilities::SetHomeFolder(home.string());
	CheckMegaDrive(fs::absolute(argv[1]).string());
	fs::remove_all(home);
	std::cout << (_failures ? std::to_string(_failures) + " failed\n" : "all passed\n");
	return _failures ? 1 : 0;
}
