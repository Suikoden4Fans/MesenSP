// check.cpp - Arcade games regression checks (mise run test:arcade)
//
// arcade-check programs DIR EXPECTED [--record]
//   Runs every game listed in EXPECTED and compares the checksums of what it showed (pictures), stored (RAM) and played (sound) with the
//   ones in the list: normally, and with the debugger. They were recorded when the same programs gave the same results in MAME, see
//   docs/research/arcade-verification-findings.md. --record writes a new list from the files in DIR.
//
// arcade-check features DIR [PART...]
//   Files, controls, switches, cheats, frozen memory, memory viewer, saved data, and a game that runs in its own thread with the debugger.
//   Only runs the given parts: files, input, switches, cheats, freeze, memory, battery, debugger.
//
// The games are made by tests/Arcade/gen.py.

#include "pch.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <thread>
#include <unistd.h>
#define private public
#define protected public
#include "Shared/Emulator.h"
#include "Shared/BaseControlDevice.h"
#include "Arcade/ArcadeConsole.h"
#include "Arcade/Cps1/Cps1Board.h"
#include "Arcade/Sound/Cps1SoundChips.h"
#include "Arcade/Sound/QSoundChip.h"
#include "Debugger/Breakpoint.h"
#undef private
#undef protected
#include "Arcade/ArcadeControlManager.h"
#include "Arcade/ArcadeM68k.h"
#include "Arcade/ArcadeRomLoader.h"
#include "Arcade/ArcadeZ80.h"
#include "Arcade/Input/ArcadeController.h"
#include "Arcade/Input/ArcadeSwitches.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/FrozenAddressManager.h"
#include "Debugger/IDebugger.h"
#include "Debugger/MemoryDumper.h"
#include "Shared/CheatManager.h"
#include "Shared/EmuSettings.h"
#include "Shared/Interfaces/IKeyManager.h"
#include "Shared/KeyManager.h"
#include "Shared/MessageManager.h"
#include "Shared/SaveStateManager.h"
#include "Utilities/ArchiveReader.h"
#include "Utilities/CRC32.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/StringUtilities.h"
#include "Utilities/VirtualFile.h"

namespace fs = std::filesystem;

class TestConsole
{
private:
	static inline vector<EmuSettings*> _settings;

public:
	Emulator Emu;
	ArcadeConsole* Console = nullptr;

	TestConsole()
	{
		EmuSettings* settings = Emu.GetSettings();
		settings->SetFlag(EmulationFlags::TestMode);
		settings->SetFlag(EmulationFlags::MaximumSpeed);
		settings->GetPreferences().RewindBufferSize = 0;
		settings->GetPreferences().AutoSaveStateDelay = 0;

		for(ControllerConfig* port : { &GetConfig().Port1, &GetConfig().Port2, &GetConfig().Port3, &GetConfig().Port4 }) {
			port->Type = ControllerType::ArcadeController;
		}
		GetConfig().Switches.Type = ControllerType::ArcadeSwitches;

		Emu.Initialize(false);
		_settings.push_back(settings);
		KeyManager::SetSettings(settings);
		Emu._isRunAheadFrame = true; //No video output
	}

	~TestConsole()
	{
		Emu.Release();

		//The key manager only knows the settings of one emulator
		_settings.erase(std::find(_settings.begin(), _settings.end(), Emu.GetSettings()));
		if(!_settings.empty()) {
			KeyManager::SetSettings(_settings.back());
		}
	}

	ArcadeConfig& GetConfig() { return Emu.GetSettings()->GetArcadeConfig(); }

	bool Load(fs::path path, bool startThread = false)
	{
		Console = nullptr;
		if(!Emu.LoadRom(VirtualFile(path.string()), VirtualFile(), startThread) || Emu.GetConsoleType() != ConsoleType::Arcade) {
			return false;
		}
		Console = (ArcadeConsole*)Emu.GetConsoleUnsafe();
		return true;
	}

	void Run(int frames = 3)
	{
		for(int i = 0; i < frames; i++) {
			Console->RunFrame();
		}
	}

	Cps1Board* GetBoard() { return (Cps1Board*)Console->GetBoard(); }
	uint8_t* GetMemory(MemoryType type) { return (uint8_t*)Emu.GetMemory(type).Memory; }

	//Variables of the 68000's program (tests/Arcade/main.s)
	uint16_t ReadWord(uint32_t addr)
	{
		uint8_t* ram = GetMemory(MemoryType::ArcadeWorkRam);
		return (ram[addr & 0xFFFF] << 8) | ram[(addr + 1) & 0xFFFF];
	}
	uint16_t GetFrames() { return ReadWord(0xFF8004); }

	//The inputs that the program has read in the last interrupt: players, coins, and the 3 groups of switches
	uint16_t GetInput(int index) { return ReadWord(0xFF8010 + index * 2); }

	Debugger* InitDebugger()
	{
		Emu.InitDebugger();
		OpenDebuggerWindows(true);
		return Emu.InternalGetDebugger();
	}

	//The application does this when it opens or closes the windows
	void OpenDebuggerWindows(bool isOpen)
	{
		Emu.GetSettings()->SetDebuggerFlag(DebuggerFlags::ArcadeM68kDebuggerEnabled, isOpen);
		Emu.GetSettings()->SetDebuggerFlag(DebuggerFlags::ArcadeZ80DebuggerEnabled, isOpen);
	}
};

struct ProgramResult
{
	uint32_t Pictures = 0;
	uint32_t Ram = 0;
	uint32_t Sound = 0;

	string ToString() const
	{
		return " " + HexUtilities::ToHex32(Pictures) + " " + HexUtilities::ToHex32(Ram) + " " + HexUtilities::ToHex32(Sound);
	}
};

static uint32_t UpdateChecksum(uint32_t checksum, void* data, size_t size)
{
	return CRC32::GetCRC((uint8_t*)data, size) * 31 + checksum * 0x01000193;
}

//Number of pictures for each kind of test (the folders of gen.py)
static int GetFrameCount(const string& name)
{
	static const std::map<string, int> counts = { { "pictures", 135 }, { "registers", 10 }, { "sound", 460 }, { "qsound", 240 }, { "eeprom", 30 }, { "raster", 80 } };
	auto result = counts.find(name.substr(0, name.find('/')));
	return result == counts.end() ? 0 : result->second;
}

static bool RunProgram(const string& folder, const string& name, ProgramResult& result, bool useDebugger = false)
{
	fs::remove_all(FolderUtilities::GetSaveFolder()); //Always starts with an empty EEPROM
	TestConsole test;
	if(!test.Load(fs::path(folder) / (name + ".zip"))) {
		return false;
	}
	if(useDebugger) {
		test.InitDebugger();
	}

	vector<int32_t> sound;
	if(test.GetBoard()->GetSoundChips()) {
		test.GetBoard()->GetSoundChips()->SetObserver([&](int32_t left, int32_t right, int32_t voices) { sound.insert(sound.end(), { left, right, voices }); });
	} else {
		test.GetBoard()->GetQSound()->SetObserver([&](int32_t left, int32_t right) { sound.insert(sound.end(), { left, right }); });
	}

	for(int i = 0, count = GetFrameCount(name); i < count; i++) {
		test.Run(1);
		PpuFrameInfo frame = test.Console->GetPpuFrame();
		result.Pictures = UpdateChecksum(result.Pictures, frame.FrameBuffer, frame.FrameBufferSize);
	}
	for(MemoryType type : { MemoryType::ArcadeWorkRam, MemoryType::ArcadeVideoRam, MemoryType::ArcadePaletteRam, MemoryType::ArcadeZ80Ram, MemoryType::ArcadeSharedRam, MemoryType::ArcadeEeprom }) {
		ConsoleMemoryInfo memory = test.Emu.GetMemory(type);
		if(memory.Size) {
			result.Ram = UpdateChecksum(result.Ram, memory.Memory, memory.Size);
		}
	}
	result.Sound = UpdateChecksum(0, sound.data(), sound.size() * sizeof(int32_t));
	if(useDebugger) {
		test.Emu.StopDebugger();
	}
	return true;
}

static int CheckPrograms(string folder, string listFile, bool record)
{
	if(record) {
		vector<string> names;
		for(const fs::directory_entry& entry : fs::recursive_directory_iterator(folder)) {
			string name = entry.path().parent_path().filename().string() + "/" + entry.path().stem().string();
			if(entry.path().extension() == ".zip" && GetFrameCount(name)) {
				names.push_back(name);
			}
		}
		std::sort(names.begin(), names.end());
		std::ofstream out(listFile);
		out << "# Game (written by gen.py), then the checksums of its pictures, of the RAM at the end, and of its sound\n";
		for(const string& name : names) {
			ProgramResult result;
			if(!RunProgram(folder, name, result)) {
				std::cerr << "could not load " << name << "\n";
				return 1;
			}
			out << name << result.ToString() << "\n";
		}
		std::cout << names.size() << " games recorded\n";
		return 0;
	}

	std::ifstream list(listFile);
	string line;
	int count = 0;
	int debuggerCount = 0;
	int failures = 0;
	while(std::getline(list, line)) {
		if(line.empty() || line[0] == '#') {
			continue;
		}
		size_t separator = line.find(' ');
		string name = line.substr(0, separator);
		//The debugger changes nothing. It's slow: only for some of the pictures.
		bool useDebugger = GetFrameCount(name) != 135 || count % 8 == 0;
		for(bool debugger : { false, true }) {
			if(debugger && !useDebugger) {
				continue;
			}
			ProgramResult result;
			(debugger ? debuggerCount : count)++;
			if(!RunProgram(folder, name, result, debugger)) {
				std::cout << "FAIL " << name << ": not loaded\n";
				failures++;
			} else if(result.ToString() != line.substr(separator)) {
				std::cout << "FAIL " << name << (debugger ? " with the debugger" : "") << ": pictures, RAM, sound" << result.ToString() << ", expected" << line.substr(separator) << "\n";
				failures++;
			}
		}
	}
	std::cout << count << " games, " << debuggerCount << " of them also with the debugger: " << failures << " different\n";
	return count > 0 && failures == 0 ? 0 : 1;
}

//A keyboard whose keys are pressed by the tests
class TestKeyManager final : public IKeyManager
{
public:
	std::set<uint16_t> PressedKeys;

	void RefreshState() override {}
	void UpdateDevices() override {}
	bool IsMouseButtonPressed(MouseButton button) override { return false; }
	bool IsKeyPressed(uint16_t keyCode) override { return keyCode != 0 && PressedKeys.count(keyCode) > 0; }
	vector<uint16_t> GetPressedKeys() override { return {}; }
	string GetKeyName(uint16_t keyCode) override { return ""; }
	uint16_t GetKeyCode(string keyName) override { return 0; }
	bool SetKeyState(uint16_t scanCode, bool state) override { return false; }
	void ResetKeyState() override {}
	void SetDisabled(bool disabled) override {}
};

#include "debugger.h"

class FeatureChecks final
{
private:
	fs::path _folder;
	int _failures = 0;
	TestKeyManager _keys;

	void Check(string name, bool passed)
	{
		std::cout << (passed ? "ok   " : "FAIL ") << name << "\n"
					 << std::flush;
		_failures += passed ? 0 : 1;
	}

	static string GetTitle(fs::path path)
	{
		unique_ptr<ArchiveReader> reader = ArchiveReader::GetReader(path.string());
		return reader ? ArcadeRomLoader::GetGameTitle(*reader, path.string()) : "";
	}

	void CheckFiles()
	{
		struct Case
		{
			const char* Path;
			const char* Title; //Empty if it isn't an arcade game
			const char* Name; //Empty if it can't be loaded
		};
		const Case cases[] = {
			{ "versions/sf2.zip", "Street Fighter II: The World Warrior (World 910522)", "sf2" },
			{ "versions/sf2j.zip", "Street Fighter II: The World Warrior (Japan 911210, CPS-B-13)", "sf2j" },
			{ "versions/Street Fighter II (Japan).zip", "Street Fighter II: The World Warrior (Japan 911210, CPS-B-13)", "sf2j" },
			{ "alone/sf2j.zip", "Street Fighter II: The World Warrior (Japan 911210, CPS-B-13)", "" },
			{ "alone/other.zip", "", "" },
			{ "checks/sf2.zip", "Street Fighter II: The World Warrior (World 910522)", "sf2" }
		};
		for(const Case& item : cases) {
			string title = GetTitle(_folder / item.Path);
			TestConsole test;
			bool loaded = test.Load(_folder / item.Path);
			bool ok = title == item.Title && loaded == (item.Name[0] != 0);
			if(loaded) {
				ok &= string(test.Console->GetGameInfo()->Name) == item.Name;
				test.Run(10);
				ok &= test.GetFrames() > 5; //The program runs
			}
			Check(string("file ") + item.Path, ok);
			if(!ok) {
				std::cout << "     " << title << ", " << (loaded ? test.Console->GetGameInfo()->Name : "not loaded") << "\n";
			}
		}

		MessageManager::ClearLog();
		{
			TestConsole test;
			test.Load(_folder / "alone/sf2j.zip");
		}
		string log = MessageManager::GetLog();
		string error = ArcadeRomLoader::TakeLastError();
		Check("files of the main version are missing: message", log.find("Missing files") != string::npos && error.find("sf2j.zip\tsf2.zip\t") == 0 && ArcadeRomLoader::TakeLastError().empty());

		TestConsole test;
		bool ok = !test.Load(_folder / "versions/sf2qp1.zip");
		Check("incomplete game", ok);
	}

	//Presses a key, and returns what has changed in the inputs of the program
	uint16_t GetChange(TestConsole& test, int input, uint16_t key)
	{
		_keys.PressedKeys.clear();
		test.Run(3);
		uint16_t before = test.GetInput(input);
		_keys.PressedKeys.insert(key);
		test.Run(3);
		uint16_t after = test.GetInput(input);
		_keys.PressedKeys.clear();
		test.Run(3);
		return before ^ after;
	}

	//All the keys of a player have another number
	static void SetKeys(ControllerConfig& config, uint16_t first)
	{
		KeyMapping& m = config.Keys.Mapping1;
		for(uint16_t* key : { &m.Up, &m.Down, &m.Left, &m.Right, &m.A, &m.B, &m.X, &m.Y, &m.Start, &m.Select }) {
			*key = first++;
		}
		for(int i = 0; i < 8; i++) {
			m.CustomKeys[i] = first++;
		}
	}

	enum Key
	{
		KeyUp = 1,
		KeyDown,
		KeyLeft,
		KeyRight,
		KeyA,
		KeyB,
		KeyX,
		KeyY,
		KeyStart,
		KeyCoin,
		KeyFight1,
		KeyTurnLeft = KeyFight1 + 6,
		KeyTurnRight,
		KeyPlayer2 = 101,
		KeyService = 501,
		KeyTest
	};

	void Prepare(TestConsole& test)
	{
		ArcadeConfig& config = test.GetConfig();
		SetKeys(config.Port1, 1);
		SetKeys(config.Port2, KeyPlayer2);
		SetKeys(config.Port3, 201);
		SetKeys(config.Port4, 301);
		config.Switches.Keys.Mapping1.CustomKeys[0] = KeyService;
		config.Switches.Keys.Mapping1.CustomKeys[1] = KeyTest;
	}

	void CheckInput()
	{
		//Players: bits 0-7 for the first one (right, left, down, up, buttons 1-3), 8-15 for the second one. Coins: bits 8-15.
		static constexpr int Players = 0;
		static constexpr int Coins = 1;
		{
			TestConsole test;
			Prepare(test);
			bool ok = test.Load(_folder / "checks/ffight.zip");
			test.Run(10);
			ok &= test.GetInput(Players) == 0xFFFF && test.GetInput(Coins) == 0xFFFF;
			ok &= GetChange(test, Players, KeyRight) == 0x01 && GetChange(test, Players, KeyLeft) == 0x02 && GetChange(test, Players, KeyDown) == 0x04 && GetChange(test, Players, KeyUp) == 0x08;
			ok &= GetChange(test, Players, KeyA) == 0x10 && GetChange(test, Players, KeyB) == 0x20 && GetChange(test, Players, KeyX) == 0x40;
			ok &= GetChange(test, Players, KeyPlayer2) == 0x0800 && GetChange(test, Players, KeyPlayer2 + KeyB - 1) == 0x2000;
			ok &= GetChange(test, Players, KeyFight1) == 0;
			Check("controls of 2 players", ok);

			ok = GetChange(test, Coins, KeyCoin) == 0x0100 && GetChange(test, Coins, KeyPlayer2 + KeyCoin - 1) == 0x0200;
			ok &= GetChange(test, Coins, KeyStart) == 0x1000 && GetChange(test, Coins, KeyPlayer2 + KeyStart - 1) == 0x2000;
			ok &= GetChange(test, Coins, KeyService) == 0x0400 && GetChange(test, Coins, KeyTest) == 0x4000;
			Check("coins, start, and the buttons inside of the machine", ok);
		}
		{
			//The kicks are in a register of the CPS-B chip
			TestConsole test;
			Prepare(test);
			bool ok = test.Load(_folder / "checks/sf2.zip");
			test.Run(10);
			for(int i = 0; i < 3; i++) {
				ok &= GetChange(test, Players, KeyFight1 + i) == (0x10 << i) && GetChange(test, Players, KeyPlayer2 + KeyFight1 - 1 + i) == (0x1000 << i);

				test.Run(3);
				uint16_t before = test.GetBoard()->Peek(0x800176);
				_keys.PressedKeys = { (uint16_t)(KeyFight1 + 3 + i) };
				test.Run(3);
				ok &= (before ^ test.GetBoard()->Peek(0x800176)) == (1 << i);
				_keys.PressedKeys.clear();
			}
			ok &= GetChange(test, Players, KeyA) == 0; //(These keys are for the other games)
			Check("6 buttons", ok);
		}
		{
			TestConsole test;
			Prepare(test);
			bool ok = test.Load(_folder / "checks/captcomm.zip");
			test.Run(10);
			//Players 3 and 4
			for(int player = 2; player < 4; player++) {
				uint32_t addr = player == 2 ? 0x800176 : 0x800178;
				uint16_t before = test.GetBoard()->Peek(addr);
				_keys.PressedKeys = { (uint16_t)(player * 100 + KeyUp) };
				test.Run(3);
				ok &= (before ^ test.GetBoard()->Peek(addr)) == 0x08;
				_keys.PressedKeys.clear();
				test.Run(3);
			}
			Check("4 players", ok);
		}
		{
			TestConsole test;
			Prepare(test);
			bool ok = test.Load(_folder / "checks/forgottn.zip");
			test.Run(10);
			auto getDial = [&](int player) { return (test.GetBoard()->Peek(0x800052 + player * 8) & 0xFF) | ((test.GetBoard()->Peek(0x800054 + player * 8) & 0x0F) << 8); };
			ok &= getDial(0) == 0 && getDial(1) == 0;
			_keys.PressedKeys = { KeyTurnRight };
			test.Run(4);
			_keys.PressedKeys = { KeyPlayer2 + KeyTurnLeft - 1 };
			test.Run(3);
			ok &= getDial(0) == 80 && getDial(1) == 0x1000 - 60;
			test.GetBoard()->Write(0x800040, 0, 0xFFFF); //Reset of the first dial
			ok &= getDial(0) == 0 && getDial(1) == 0x1000 - 60;
			_keys.PressedKeys.clear();
			Check("dials of Forgotten Worlds", ok);
		}
		{
			TestConsole test;
			Prepare(test);
			bool ok = test.Load(_folder / "checks/mpumpkin.zip");
			test.Run(10);
			//A handle with 4 positions: each key moves it by one
			vector<int> positions;
			for(int i = 0; i < 5; i++) {
				positions.push_back(test.GetInput(Players) & 0x03);
				_keys.PressedKeys = { KeyRight };
				test.Run(3);
				_keys.PressedKeys.clear();
				test.Run(3);
			}
			ok &= positions == vector<int>({ 0, 1, 3, 2, 0 });
			Check("handle", ok);
		}
		{
			TestConsole test;
			uint32_t rotation = 0;
			bool ok = test.Load(_folder / "checks/1941.zip");
			test.Console->GetScreenRotationOverride(rotation);
			ok &= rotation == 270;
			test.GetConfig().AutoRotate = false;
			rotation = 0;
			test.Console->GetScreenRotationOverride(rotation);
			ok &= rotation == 0;
			Check("vertical screen", ok);
		}
	}

	void CheckSwitches()
	{
		TestConsole test;
		bool ok = test.Load(_folder / "checks/willow.zip");
		vector<string> lines = StringUtilities::Split(test.Console->GetDescription(), '\n');
		vector<string> header = StringUtilities::Split(lines[0], '\t');
		ok &= header.size() == 2 && header[0] == "Willow (World)" && std::stoul(header[1]) == 0xFAFFFF;
		for(size_t i = 1; i < lines.size(); i++) {
			vector<string> fields = StringUtilities::Split(lines[i], '\t');
			ok &= fields.size() >= 9 && (fields.size() & 1) == 1; //At least 2 positions
			uint32_t mask = std::stoul(fields[1]);
			bool hasDefault = false;
			for(size_t j = 5; j + 1 < fields.size(); j += 2) {
				ok &= (std::stoul(fields[j]) & ~mask) == 0;
				hasDefault |= std::stoul(fields[j]) == (0xFAFFFF & mask) || fields[2] != "0";
			}
			ok &= hasDefault;
		}
		Check("list of switches (" + std::to_string(lines.size() - 1) + ")", ok && lines.size() > 10);

		//The program reads the same value in both halves of the bus, or only in the upper one
		test.Run(10);
		ok = test.GetInput(2) >> 8 == 0xFF && test.GetInput(3) >> 8 == 0xFF && test.GetInput(4) >> 8 == 0xFA;
		GameConfig config = {};
		config.DipSwitches = 0x80000000 | 0x123456;
		test.Emu.GetSettings()->SetGameConfig(config);
		test.Run(3);
		ok &= test.GetInput(2) >> 8 == 0x56 && test.GetInput(3) >> 8 == 0x34 && test.GetInput(4) >> 8 == 0x12;
		config.DipSwitches = 0;
		test.Emu.GetSettings()->SetGameConfig(config);
		test.Run(3);
		ok &= test.GetInput(4) >> 8 == 0xFA;
		Check("positions of the switches", ok);
	}

	void SetCheats(TestConsole& test, vector<string> texts)
	{
		vector<CheatCode> codes;
		for(string& text : texts) {
			CheatCode code = {};
			code.Type = CheatType::ArcadeCustom;
			memcpy(code.Code, text.c_str(), text.size());
			codes.push_back(code);
		}
		test.Emu.GetCheatManager()->SetCheats(codes.data(), (uint32_t)codes.size());
	}

	void CheckCheats()
	{
		TestConsole test;
		bool ok = test.Load(_folder / "checks/sf2.zip");
		test.Run(10);
		uint8_t* ram = test.GetMemory(MemoryType::ArcadeWorkRam);
		SetCheats(test, { "FF9001:5A", "FF9002:1234", "FF9005=07", "ff9006:C0FF" });
		test.Run(2);
		ok &= ram[0x9000] == 0 && ram[0x9001] == 0x5A && ram[0x9002] == 0x12 && ram[0x9003] == 0x34 && ram[0x9005] == 0x07 && ram[0x9006] == 0xC0 && ram[0x9007] == 0xFF;
		ram[0x9001] = 0;
		test.Run(1);
		ok &= ram[0x9001] == 0x5A;
		test.Emu.GetCheatManager()->ClearCheats();
		ram[0x9001] = 1;
		test.Run(2);
		ok &= ram[0x9001] == 1;
		Check("cheats in the RAM", ok);

		//ROM: the processor reads the value of the cheat
		auto read = [&](uint32_t addr) { return ((ArcadeM68k*)test.Console->GetCpu())->BusRead(true, true, addr, M68kAccess::Data); };
		uint16_t original = read(0x20010);
		SetCheats(test, { "020011:5A" });
		ok = read(0x20010) == ((original & 0xFF00) | 0x5A);
		SetCheats(test, { "020010:1234" });
		ok &= read(0x20010) == 0x1234;
		test.Emu.GetCheatManager()->ClearCheats();
		ok &= read(0x20010) == original;
		Check("cheats in the ROM", ok);

		ok = true;
		for(string text : { "FF9001", "FF9001:", "GG9001:12", "FF9001:123", "9001:12:34" }) {
			SetCheats(test, { text });
			ok &= !test.Emu.GetCheatManager()->HasCheats<CpuType::ArcadeM68k>() && test.Emu.GetCheatManager()->GetCheats().empty();
		}
		Check("wrong cheats", ok);
	}

	void CheckFreeze()
	{
		TestConsole test;
		bool ok = test.Load(_folder / "checks/sf2.zip");
		test.Run(10);
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();

		//The 68000 increments this word for each picture
		FrozenAddressManager* freezer = debugger->GetFrozenAddressManager(CpuType::ArcadeM68k);
		auto getFrames = [&]() { return memory->GetMemoryValue16(MemoryType::ArcadeMemory, 0xFF8004); };
		uint16_t frames = getFrames();
		test.Run(3);
		ok &= getFrames() == frames + 3;
		freezer->UpdateFrozenAddresses(0xFF8004, 0xFF8005, true);
		test.Run(3);
		ok &= getFrames() == frames + 3;
		freezer->UpdateFrozenAddresses(0xFF8004, 0xFF8005, false);
		test.Run(3);
		ok &= getFrames() == frames + 6;
		Check("frozen word", ok);

		//Only the lower byte
		memory->SetMemoryValue(MemoryType::ArcadeWorkRam, 0x8004, 0x12);
		memory->SetMemoryValue(MemoryType::ArcadeWorkRam, 0x8005, 0xFE);
		freezer->UpdateFrozenAddresses(0xFF8005, 0xFF8005, true);
		test.Run(4);
		ok = getFrames() == 0x12FE;
		memory->SetMemoryValue(MemoryType::ArcadeWorkRam, 0x8005, 0xFF);
		test.Run(2); //$12FF + 1 = $1300: the upper byte changes
		ok &= getFrames() == 0x14FF;
		freezer->UpdateFrozenAddresses(0xFF8005, 0xFF8005, false);
		Check("frozen byte of a word", ok);

		//The Z80 counts its interrupts
		FrozenAddressManager* soundFreezer = debugger->GetFrozenAddressManager(CpuType::ArcadeZ80);
		auto getTicks = [&]() { return memory->GetMemoryValue16(MemoryType::ArcadeZ80Memory, 0xD600); };
		uint16_t ticks = getTicks();
		test.Run(3);
		ok = getTicks() > ticks + 10;
		soundFreezer->UpdateFrozenAddresses(0xD600, 0xD601, true);
		ticks = getTicks();
		test.Run(3);
		ok &= getTicks() == ticks;
		soundFreezer->UpdateFrozenAddresses(0xD600, 0xD601, false);
		test.Run(3);
		ok &= getTicks() > ticks + 10;
		Check("frozen RAM of the Z80", ok);
		test.Emu.StopDebugger();
	}

	void CheckMemory()
	{
		for(string name : { "sf2", "dino" }) {
			TestConsole test;
			bool ok = test.Load(_folder / "checks" / (name + ".zip"));
			test.Run(10);
			Debugger* debugger = test.InitDebugger();
			MemoryDumper* memory = debugger->GetMemoryDumper();

			//Every memory has the size that the board has, and its bytes can be changed
			vector<std::pair<MemoryType, uint32_t>> sizes = {
				{ MemoryType::ArcadeMemory, 0x1000000 },
				{ MemoryType::ArcadeZ80Memory, 0x10000 },
				{ MemoryType::ArcadePrgRom, name == "sf2" ? 0x120000 : 0x180000 },
				{ MemoryType::ArcadeWorkRam, 0x10000 },
				{ MemoryType::ArcadeVideoRam, 0x30000 },
				{ MemoryType::ArcadePaletteRam, 0x1800 },
				{ MemoryType::ArcadeZ80Ram, name == "sf2" ? 0x800 : 0 },
				{ MemoryType::ArcadeSharedRam, name == "sf2" ? 0 : 0x2000 },
				{ MemoryType::ArcadeZ80OpCodes, name == "sf2" ? 0 : 0x8000 },
				{ MemoryType::ArcadeEeprom, name == "sf2" ? 0 : 0x80 }
			};
			for(auto [type, size] : sizes) {
				if(memory->GetMemorySize(type) != size) {
					std::cout << "     size of memory " << (int)type << ": " << HexUtilities::ToHex(memory->GetMemorySize(type)) << "\n";
					ok = false;
				}
			}
			for(MemoryType type : { MemoryType::ArcadeWorkRam, MemoryType::ArcadeVideoRam, MemoryType::ArcadePaletteRam, MemoryType::ArcadePrgRom, MemoryType::ArcadeGraphicsRom, MemoryType::ArcadeSampleRom, name == "sf2" ? MemoryType::ArcadeZ80Ram : MemoryType::ArcadeSharedRam }) {
				memory->SetMemoryValue(type, 0x123, 0xA7);
				ok &= memory->GetMemoryValue(type, 0x123) == 0xA7 && test.GetMemory(type)[0x123] == 0xA7;
			}
			Check("memories of " + name, ok);

			//Addresses of the processors
			struct Case
			{
				MemoryType Cpu;
				uint32_t Address;
				MemoryType Type;
				uint32_t Position;
			};
			vector<Case> cases = {
				{ MemoryType::ArcadeMemory, 0x001234, MemoryType::ArcadePrgRom, 0x1234 },
				{ MemoryType::ArcadeMemory, 0xFF9235, MemoryType::ArcadeWorkRam, 0x9235 },
				{ MemoryType::ArcadeMemory, 0x901235, MemoryType::ArcadeVideoRam, 0x1235 },
				{ MemoryType::ArcadeZ80Memory, 0x7001, MemoryType::ArcadeZ80Rom, 0x7001 }
			};
			if(name == "sf2") {
				cases.push_back({ MemoryType::ArcadeZ80Memory, 0xD401, MemoryType::ArcadeZ80Ram, 0x401 });
			} else {
				cases.push_back({ MemoryType::ArcadeZ80Memory, 0xC401, MemoryType::ArcadeSharedRam, 0x401 });
				cases.push_back({ MemoryType::ArcadeMemory, 0xF18803, MemoryType::ArcadeSharedRam, 0x401 });
				cases.push_back({ MemoryType::ArcadeMemory, 0xF1E803, MemoryType::ArcadeSharedRam, 0x1401 });
			}
			ok = true;
			for(const Case& item : cases) {
				memory->SetMemoryValue(item.Cpu, item.Address, 0x3C);
				ok &= memory->GetMemoryValue(item.Type, item.Position) == 0x3C;
				memory->SetMemoryValue(item.Type, item.Position, 0xC5);
				ok &= memory->GetMemoryValue(item.Cpu, item.Address) == 0xC5;
				AddressInfo address = debugger->GetAbsoluteAddress({ (int32_t)item.Address, item.Cpu });
				ok &= address.Address == (int32_t)item.Position && address.Type == item.Type;
				address = debugger->GetRelativeAddress({ (int32_t)item.Position, item.Type }, DebugUtilities::ToCpuType(item.Cpu));
				if(address.Address != (int32_t)item.Address) {
					std::cout << "     " << HexUtilities::ToHex24(item.Address) << ": " << HexUtilities::ToHex24(address.Address) << "\n";
					ok = false;
				}
			}
			//The whole memory at once, like in the window
			vector<uint8_t> all(0x1000000);
			memory->GetMemoryState(MemoryType::ArcadeMemory, all.data());
			ok &= all[0xFF9235] == 0xC5 && all[0x901235] == 0xC5 && all[0x800018] == test.GetInput(1) >> 8 && all[0x600000] == 0;
			Check("addresses of " + name, ok);

			//Nothing happens in the game when its memory is only read
			uint16_t frames = test.GetFrames();
			for(int i = 0; i < 3; i++) {
				memory->GetMemoryState(MemoryType::ArcadeMemory, all.data());
				memory->GetMemoryState(MemoryType::ArcadeZ80Memory, all.data());
				test.Run(1);
			}
			Check("reading the memory of " + name + " while it runs", test.GetFrames() == frames + 3);
			test.Emu.StopDebugger();
		}
	}

	void CheckBattery()
	{
		for(string name : { "dino", "ganbare" }) {
			fs::remove_all(FolderUtilities::GetSaveFolder());
			bool ok = true;
			MemoryType type = name == "dino" ? MemoryType::ArcadeEeprom : MemoryType::ArcadeMemory;
			for(int i = 0; i < 2; i++) {
				TestConsole test;
				ok &= test.Load(_folder / "checks" / (name + ".zip"));
				if(name == "dino") {
					uint8_t* data = test.GetMemory(MemoryType::ArcadeEeprom);
					ok &= data[5] == (i == 0 ? 0xFF : 0x42);
					data[5] = 0x42;
				} else {
					//The clock chip has the lower half of the RAM: the program clears it, and writes the number of pictures
					test.Run(20);
					ok &= (test.GetBoard()->Peek(0xFF8004) & 0xFF) > 10;
				}
				test.Console->SaveBattery();
			}
			ok &= fs::exists(fs::path(FolderUtilities::GetSaveFolder()) / (name + ".sav"));
			Check("saved data of " + name, ok);
		}
	}

public:
	FeatureChecks(string folder)
	{
		_folder = folder;
		KeyManager::RegisterKeyManager(&_keys);
	}

	~FeatureChecks() { KeyManager::RegisterKeyManager(nullptr); }

	int Run(vector<string> parts)
	{
		auto has = [&](string part) { return parts.empty() || std::find(parts.begin(), parts.end(), part) != parts.end(); };
		if(has("files")) {
			CheckFiles();
		}
		if(has("input")) {
			CheckInput();
		}
		if(has("switches")) {
			CheckSwitches();
		}
		if(has("cheats")) {
			CheckCheats();
		}
		if(has("freeze")) {
			CheckFreeze();
		}
		if(has("memory")) {
			CheckMemory();
		}
		if(has("battery")) {
			CheckBattery();
		}
		if(has("debugger")) {
			for(string game : { "sf2", "dino" }) {
				CheckDebugger(_folder, game, [&](string name, bool ok) { Check(name, ok); });
			}
		}
		std::cout << (_failures ? std::to_string(_failures) + " failed\n" : "all passed\n");
		return _failures ? 1 : 0;
	}
};

int main(int argc, char* argv[])
{
	if(argc < 3) {
		std::cerr << "arcade-check programs DIR EXPECTED [--record]\narcade-check features DIR [PART...]\n";
		return 2;
	}

	fs::path home = fs::temp_directory_path() / ("arcade-check-" + std::to_string(getpid()));
	fs::create_directories(home);
	FolderUtilities::SetHomeFolder(home.string());

	int result = 2;
	string mode = argv[1];
	if(mode == "programs" && argc >= 4) {
		result = CheckPrograms(argv[2], argv[3], argc > 4 && string(argv[4]) == "--record");
	} else if(mode == "features") {
		FeatureChecks checks(argv[2]);
		result = checks.Run(vector<string>(argv + 3, argv + argc));
	}
	fs::remove_all(home);
	return result;
}
