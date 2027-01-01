//The debugger with the test programs of tests/Arcade (debug.s, debug.asm): see tools/debugger-check/m68k-z80.h

#pragma once
#include "tools/debugger-check/m68k-z80.h"

static void CheckDebugger(fs::path folder, string game, std::function<void(string, bool)> check)
{
	TestConsole test;
	test.Emu._isRunAheadFrame = false;
	if(!test.Load(folder / "debugger" / (game + ".zip"), true)) {
		check("debugger/" + game + ".zip", false);
		return;
	}

	ArcadeConsole* console = test.Console;
	bool isQSound = game == "dino"; //Its program for the Z80 is encrypted, like the real one
	DebuggerTarget target = {};
	target.Name = game;
	target.Emu = &test.Emu;
	target.Main = CpuType::ArcadeM68k;
	target.Sound = CpuType::ArcadeZ80;
	target.MainMemory = MemoryType::ArcadeMemory;
	target.WorkRam = MemoryType::ArcadeWorkRam;
	target.ProgramRom = MemoryType::ArcadePrgRom;
	target.SoundMemory = MemoryType::ArcadeZ80Memory;
	target.SoundProgram = MemoryType::ArcadeZ80Rom;
	target.SoundRam = isQSound ? MemoryType::ArcadeSharedRam : MemoryType::ArcadeZ80Ram;
	target.OtherRam = { MemoryType::ArcadeVideoRam, MemoryType::ArcadePaletteRam };
	target.IsSoundProgramEncrypted = isQSound;
	target.SoundVariables = isQSound ? 0xF000 : 0xD000;
	target.SoundRamOffset = isQSound ? 0x1000 : 0;
	target.SoundCommand = isQSound ? 0xC000 : 0xF008;
	target.GraphicsAddress = 0x900008;
	target.SwitchesAddress = 0x80001A;
	target.CommandAddress = 0x800181;
	target.ClocksPerLine = console->GetBoard()->GetCyclesPerScanline();
	target.LineCount = console->GetBoard()->GetScanlineCount();
	target.ClocksPerFrame = target.ClocksPerLine * target.LineCount;
	target.ScriptCpuNames[0] = "arcadeM68k";
	target.ScriptCpuNames[1] = "arcadeZ80";
	target.ScriptMemoryNames[0] = "arcadeMemory";
	target.ScriptMemoryNames[1] = "arcadeZ80Memory";
	target.ScriptMemoryNames[2] = "arcadeWorkRam";
	target.ScriptRegister = "cpu.d[4]";
	target.ScreenSize = "384x224";
	target.GetState = [=]() { return console->GetCpu()->GetState(); };
	target.GetSoundState = [=]() { return console->GetSoundCpu()->GetState(); };
	target.GetSoundClock = [=]() { return console->GetSoundCpu()->GetCycleCount(); };
	target.GetVideoPosition = [=](uint32_t& line, uint32_t& cycle, uint32_t& frame) {
		ArcadeVideoState video = console->GetState().Video;
		line = video.Scanline;
		cycle = video.Cycle;
		frame = video.FrameCount;
	};
	target.OpenWindows = [&](bool isOpen) { test.OpenDebuggerWindows(isOpen); };
	DebuggerChecker(target, check).Run();
}
