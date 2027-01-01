// check.cpp - Nintendo 64 regression checks (mise run test:n64)
//
// n64-check programs DIR EXPECTED [--record]
//   Runs every program listed in EXPECTED and compares the checksums of what it showed (picture), stored (RAM) and
//   played (sound) with the ones in the list: normally, with the memory viewer, and with the debugger, which has its own results (its
//   time is the one of the engine's interpreters, not the one of the recompilers). --record writes a new list from the files in DIR.
//
// n64-check features DIR [PART...]
//   Controllers, accessories, mouse, vibration, cheats, frozen memory, memory viewer, saves, files, video settings, save states, several
//   consoles, a game that runs in its own thread, and the debugger.
//   Only runs the given parts: input, pictures, cheats, freeze, memory, saves, files, states, thread, debugger, known, addresses.
//
// n64-check run ROM FRAMES PICTURE.ppm
//
// The programs are those of tests/N64 (programs.zip). The graphics card draws the pictures: this needs Vulkan (Mesa's software driver
// is enough).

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
#include <tuple>
#include <unistd.h>
#define private public
#define protected public
#include "Shared/Emulator.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Audio/SoundResampler.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Video/VideoDecoder.h"
#include "N64/N64Console.h"
#include "Debugger/Breakpoint.h"
#undef private
#undef protected
#include "N64/Input/N64Controller.h"
#include "N64/Input/N64Mouse.h"
#include "N64/N64ControlManager.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/Debugger.h"
#include "Debugger/IDebugger.h"
#include "Debugger/MemoryDumper.h"
#include "Shared/BatteryManager.h"
#include "Shared/CheatManager.h"
#include "Shared/EmuSettings.h"
#include "Shared/Interfaces/IAudioProvider.h"
#include "Shared/Interfaces/IInputProvider.h"
#include "Shared/Interfaces/IKeyManager.h"
#include "Shared/Interfaces/INotificationListener.h"
#include "Shared/KeyManager.h"
#include "Shared/MessageManager.h"
#include "Shared/NotificationManager.h"
#include "Shared/RewindManager.h"
#include "Shared/SaveStateManager.h"
#include "Utilities/ArchiveReader.h"
#include "Utilities/CRC32.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/Serializer.h"
#include "Utilities/VirtualFile.h"
#include "Utilities/ZipWriter.h"
#include "tools/debugger-windows/memory-window.h"

namespace fs = std::filesystem;

static vector<char> ReadFile(fs::path path)
{
	std::ifstream file(path, std::ios::binary);
	return vector<char>((std::istreambuf_iterator<char>(file)), {});
}

static void WriteFile(fs::path path, const vector<char>& data)
{
	std::ofstream file(path, std::ios::binary);
	file.write(data.data(), data.size());
}

class TestConsole
{
private:
	static inline vector<EmuSettings*> _settings;

public:
	Emulator Emu;
	N64Console* Console = nullptr;

	TestConsole()
	{
		EmuSettings* settings = Emu.GetSettings();
		settings->SetFlag(EmulationFlags::TestMode);
		settings->SetFlag(EmulationFlags::MaximumSpeed);
		settings->GetPreferences().RewindBufferSize = 0;
		settings->GetPreferences().AutoSaveStateDelay = 0;
		settings->GetAudioConfig().DisableDynamicSampleRate = true;
		settings->GetAudioConfig().SampleRate = 48000;

		GetConfig().Port1.Type = ControllerType::N64Controller;
		GetConfig().Port2.Type = ControllerType::N64Controller;

		Emu.Initialize(false);
		_settings.push_back(settings);
		KeyManager::SetSettings(settings);
		Emu._isRunAheadFrame = true;
	}

	~TestConsole()
	{
		Emu.Release();

		//The key manager only knows the settings of one emulator: they must still exist when another console of this test is used
		_settings.erase(std::find(_settings.begin(), _settings.end(), Emu.GetSettings()));
		if(!_settings.empty()) {
			KeyManager::SetSettings(_settings.back());
		}
	}

	N64Config& GetConfig() { return Emu.GetSettings()->GetN64Config(); }

	bool Load(VirtualFile file, bool startThread = false)
	{
		Console = nullptr;
		if(!Emu.LoadRom(file, VirtualFile(), startThread) || Emu.GetConsoleType() != ConsoleType::N64) {
			return false;
		}
		Console = (N64Console*)Emu.GetConsoleUnsafe();
		return true;
	}

	bool Load(fs::path path, bool startThread = false) { return Load(VirtualFile(path.string()), startThread); }

	void Run(int frames = 3)
	{
		for(int i = 0; i < frames; i++) {
			Console->RunFrame();
		}
	}

	//Without telling anyone. The engine keeps groups of 4 bytes in the order of this computer.
	void WriteRaw(MemoryType type, uint32_t offset, uint8_t value) { ((uint8_t*)Emu.GetMemory(type).Memory)[offset ^ 3] = value; }

	uint8_t Read8(MemoryType type, uint32_t offset) { return Console->ReadMemory(type, offset); }
	uint32_t Read32(MemoryType type, uint32_t offset) { return (Read8(type, offset) << 24) | (Read8(type, offset + 1) << 16) | (Read8(type, offset + 2) << 8) | Read8(type, offset + 3); }

	//Where the programs store their results (RESULT in tests/N64/src/n64.h)
	static constexpr uint32_t ResultAddress = 0x300000;
	uint32_t GetResult(int index) { return Read32(MemoryType::N64WorkRam, ResultAddress + index * 4); }
	void SetResult(int index, uint32_t value)
	{
		for(int i = 0; i < 4; i++) {
			Console->WriteMemory(MemoryType::N64WorkRam, ResultAddress + index * 4 + i, (uint8_t)(value >> (24 - i * 8)));
		}
	}

	bool RunUntilResult(int index, uint32_t value, int maxFrames)
	{
		for(int i = 0; i < maxFrames && GetResult(index) != value; i++) {
			Run(1);
		}
		return GetResult(index) == value;
	}

	Debugger* InitDebugger()
	{
		Emu.InitDebugger();
		return Emu.InternalGetDebugger();
	}

	//The application does this when it opens or closes the window
	void OpenDebuggerWindow(bool isOpen, bool isRspOpen = false)
	{
		Emu.GetSettings()->SetDebuggerFlag(DebuggerFlags::N64DebuggerEnabled, isOpen);
		Emu.GetSettings()->SetDebuggerFlag(DebuggerFlags::N64RspDebuggerEnabled, isRspOpen);
	}

	vector<uint32_t> GetPicture()
	{
		PpuFrameInfo frame = Console->GetPpuFrame();
		uint32_t* pixels = (uint32_t*)frame.FrameBuffer;
		return vector<uint32_t>(pixels, pixels + frame.Width * frame.Height);
	}
};

//Uses the controllers instead of the player
class TestInput final : public IInputProvider
{
public:
	uint32_t Buttons[4] = {}; //Bits: the "Buttons" of the devices
	int Stick[4][2] = {};
	MouseMovement Movement = {};

	bool SetInput(BaseControlDevice* device) override
	{
		uint8_t port = device->GetPort();
		for(int i = 0; i < N64Controller::Buttons::ButtonCount; i++) {
			if(Buttons[port] & (1 << i)) {
				device->SetBit(i);
			}
		}
		if(device->GetControllerType() == ControllerType::N64Controller) {
			((N64Controller*)device)->SetAnalogValue(N64Controller::AnalogInput::StickX, Stick[port][0]);
			((N64Controller*)device)->SetAnalogValue(N64Controller::AnalogInput::StickY, Stick[port][1]);
		} else if(device->GetControllerType() == ControllerType::N64Mouse) {
			device->SetMovement(Movement);
		}
		return true;
	}
};

class SoundRecorder final : public IAudioProvider
{
public:
	vector<int16_t> Samples;
	uint32_t SampleRate = 0;

	void MixAudio(int16_t* out, uint32_t sampleCount, uint32_t sampleRate) override
	{
		Samples.insert(Samples.end(), out, out + sampleCount * 2);
		SampleRate = sampleRate;
	}
};

template<typename T>
static uint32_t GetChecksum(const vector<T>& data)
{
	return CRC32::GetCRC((uint8_t*)data.data(), data.size() * sizeof(T));
}

struct ProgramResult
{
	uint32_t Program = 0;
	uint32_t Picture = 0;
	uint32_t Ram = 0;
	uint32_t Sound = 0;

	string ToString() const
	{
		std::ostringstream out;
		for(uint32_t value : { Program, Picture, Ram, Sound }) {
			out << " " << HexUtilities::ToHex32(value);
		}
		return out.str();
	}
};

static constexpr MemoryType RamTypes[] = { MemoryType::N64WorkRam, MemoryType::N64RspDmem, MemoryType::N64RspImem, MemoryType::N64SaveRam, MemoryType::N64ControllerPak1, MemoryType::N64PifRam };

static vector<uint8_t> ReadMemory(TestConsole& test, MemoryType type)
{
	vector<uint8_t> data(test.Emu.GetMemory(type).Size);
	if(!data.empty()) {
		test.Console->ReadMemory(type, 0, (uint32_t)data.size(), data.data());
	}
	return data;
}

static uint32_t GetRamChecksum(TestConsole& test)
{
	vector<uint32_t> checksums;
	for(MemoryType type : RamTypes) {
		checksums.push_back(GetChecksum(ReadMemory(test, type)));
	}
	return GetChecksum(checksums);
}

static constexpr uint32_t FrameCount = 120;

enum class RunMode
{
	Normal,
	MemoryViewer,
	Debugger
};

static bool RunProgram(fs::path path, ProgramResult& result, RunMode mode = RunMode::Normal)
{
	//The programs start without saved data
	fs::remove_all(FolderUtilities::GetSaveFolder());

	TestConsole test;
	if(!test.Load(path)) {
		return false;
	}
	result.Program = GetChecksum(ReadFile(path));

	if(mode != RunMode::Normal) {
		test.InitDebugger();
		if(mode == RunMode::Debugger) {
			test.OpenDebuggerWindow(true, true);
		}
	}

	TestInput input;
	SoundRecorder sound;
	test.Emu.RegisterInputProvider(&input);
	test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);

	vector<uint32_t> pictures;
	vector<uint32_t> ram;
	for(uint32_t i = 0; i < FrameCount; i++) {
		input.Buttons[0] = 1 << (i / 4 % 16);
		input.Buttons[1] = 1 << (i / 5 % 16);
		input.Stick[0][0] = (int)i - 45;
		input.Stick[0][1] = 45 - (int)i;
		test.Console->RunFrame();

		if(mode == RunMode::MemoryViewer) {
			//Looking at the memory must not change anything for the program
			MemoryDumper* memory = test.Emu.InternalGetDebugger()->GetMemoryDumper();
			if(i % 8 == 0) {
				vector<uint8_t> values(DebugUtilities::N64MemorySize);
				memory->GetMemoryState(MemoryType::N64Memory, values.data());
			}
			vector<uint8_t> values(0x300);
			for(uint32_t addr = 0; addr < DebugUtilities::N64MemorySize; addr += 0x4300) {
				memory->GetMemoryValues(MemoryType::N64Memory, addr, addr + 0x2FF, values.data());
			}
		}

		pictures.push_back(GetChecksum(test.GetPicture()));
		ram.push_back(GetRamChecksum(test));
	}

	result.Picture = GetChecksum(pictures);
	result.Ram = GetChecksum(ram);
	result.Sound = GetChecksum(sound.Samples);

	test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
	test.Emu.UnregisterInputProvider(&input);
	if(mode != RunMode::Normal) {
		test.OpenDebuggerWindow(false);
		test.Emu.StopDebugger();
	}
	return true;
}

static int CheckPrograms(string folder, string listFile, bool record)
{
	if(record) {
		vector<fs::path> files;
		for(const fs::directory_entry& entry : fs::directory_iterator(folder)) {
			if(entry.path().extension() == ".z64") {
				files.push_back(entry.path());
			}
		}
		std::sort(files.begin(), files.end());

		std::ofstream out(listFile);
		out << "# Program (tests/N64/src), then the checksums (CRC32) of the file and of the pictures, the RAM and the sound of 120 frames,\n";
		out << "# then the same with the debugger\n";
		for(const fs::path& path : files) {
			ProgramResult result;
			ProgramResult debuggerResult;
			if(!RunProgram(path, result) || !RunProgram(path, debuggerResult, RunMode::Debugger)) {
				std::cerr << "could not load " << path << "\n";
				return 1;
			}
			out << path.filename().string() << result.ToString() << " |" << debuggerResult.ToString() << "\n";
		}
		std::cout << files.size() << " programs recorded\n";
		return 0;
	}

	int count = 0;
	int failures = 0;
	std::ifstream list(listFile);
	string line;
	while(std::getline(list, line)) {
		if(line.empty() || line[0] == '#') {
			continue;
		}
		const size_t separator = line.find(' ');
		const size_t debuggerSeparator = line.find(" |");
		string name = line.substr(0, separator);
		static constexpr const char* modes[] = { "", " (with the memory viewer)", " (with the debugger)" };
		for(int i = 0; i < 3; i++) {
			const string expected = i == (int)RunMode::Debugger ? line.substr(debuggerSeparator + 2) : line.substr(separator, debuggerSeparator - separator);
			ProgramResult result;
			count++;
			if(!RunProgram(fs::path(folder) / name, result, (RunMode)i)) {
				std::cout << "FAIL " << name << modes[i] << ": not loaded\n";
				failures++;
				continue;
			}
			if(result.ToString() != expected) {
				std::cout << "FAIL " << name << modes[i] << ": file, picture, RAM, sound" << result.ToString() << ", expected" << expected << "\n";
				failures++;
			}
		}
	}
	std::cout << (count - failures) << "/" << count << " runs: picture, RAM and sound as expected\n";
	return count > 0 && failures == 0 ? 0 : 1;
}

//A keyboard, a mouse and a gamepad
class TestKeyManager final : public IKeyManager
{
public:
	std::set<uint16_t> PressedKeys;

	void RefreshState() override {}
	void UpdateDevices() override {}
	bool IsMouseButtonPressed(MouseButton button) override { return false; }
	bool IsKeyPressed(uint16_t keyCode) override { return PressedKeys.count(keyCode) > 0; }
	vector<uint16_t> GetPressedKeys() override { return {}; }
	string GetKeyName(uint16_t keyCode) override { return ""; }
	uint16_t GetKeyCode(string keyName) override { return 0; }
	bool SetKeyState(uint16_t scanCode, bool state) override { return false; }
	void ResetKeyState() override {}
	void SetDisabled(bool disabled) override {}

	uint16_t Vibration[2] = {};
	void SetForceFeedback(uint16_t magnitudeRight, uint16_t magnitudeLeft) override
	{
		Vibration[0] = magnitudeRight;
		Vibration[1] = magnitudeLeft;
	}
};

#include "debugger.h"
#include "features.h"

//For a look at a program: writes the last picture
static int RunFile(string file, int frames, string pictureFile)
{
	TestConsole test;
	MessageManager::SetOptions(false, true);
	if(!test.Load(fs::path(file))) {
		std::cout << "not loaded\n";
		return 1;
	}
	SoundRecorder sound;
	test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
	auto start = std::chrono::steady_clock::now();
	test.Run(frames);
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
	int64_t loudness = 0;
	for(int16_t sample : sound.Samples) {
		loudness += std::abs(sample);
	}
	if(getenv("RESULTS")) {
		for(int i = 0; i < std::stoi(getenv("RESULTS")); i++) {
			std::cout << (i % 8 == 0 ? "\n" + HexUtilities::ToHex((uint8_t)i) + ":" : "") << " " << HexUtilities::ToHex32(test.GetResult(i));
		}
		std::cout << "\n";
	}
	PpuFrameInfo frame = test.Console->GetPpuFrame();
	std::cout << frames / seconds << " frames per second, " << frame.Width << "x" << frame.Height << ", " << test.Console->GetFps() << " Hz, " << sound.Samples.size() / 2 << " samples, loudness " << loudness / std::max<size_t>(1, sound.Samples.size()) << "\n";
	std::ofstream out(pictureFile, std::ios::binary);
	out << "P6\n"
		 << frame.Width << " " << frame.Height << "\n255\n";
	for(uint32_t pixel : test.GetPicture()) {
		const char color[] = { (char)(pixel >> 16), (char)(pixel >> 8), (char)pixel };
		out.write(color, 3);
	}
	return 0;
}

int main(int argc, char** argv)
{
	vector<string> args(argv + 1, argv + argc);
	fs::path home = fs::temp_directory_path() / ("n64-check-" + std::to_string(getpid()));
	fs::create_directories(home);
	FolderUtilities::SetHomeFolder(home.string());
	MessageManager::SetOptions(false, false);

	int result = 2;
	if(args.size() >= 3 && args[0] == "programs") {
		result = CheckPrograms(args[1], args[2], args.size() > 3 && args[3] == "--record");
	} else if(args.size() >= 2 && args[0] == "features") {
		result = FeatureChecks(fs::absolute(args[1]), home).Run(vector<string>(args.begin() + 2, args.end()));
	} else if(args.size() == 4 && args[0] == "run") {
		result = RunFile(args[1], std::stoi(args[2]), args[3]);
	} else {
		std::cerr << "usage: n64-check programs DIR EXPECTED [--record] | n64-check features DIR [PART...] | n64-check run ROM FRAMES PICTURE.ppm\n";
	}
	fs::remove_all(home);
	return result;
}
