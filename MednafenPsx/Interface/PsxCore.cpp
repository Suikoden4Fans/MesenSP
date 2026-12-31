#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include "PsxCore.h"
#include "PsxEngine.h"
#include "../../Utilities/DiscList.h"

struct PsxCore::Impl
{
	IPsxCoreHost* Host = nullptr;
	PsxSettings Settings;
	PsxDiscInfo DiscInfo;
	bool IsPal = false;
	uint64_t Clock = 0;

	std::string Disc; //In the drive, empty when it's open
	PsxDeviceType Devices[PsxInput::DeviceCount] = {};
	bool IsCardConnected[2] = { true, true };
	std::vector<Cheat> Cheats;

	//Picture: with interlacing, Weave has the lines of the last 2 halves
	PsxDeinterlaceMode DeinterlaceMode = PsxDeinterlaceMode::Weave;
	std::vector<uint32_t> Weave = std::vector<uint32_t>(MaxWidth * MaxHeight);
	std::vector<uint32_t> Picture = std::vector<uint32_t>(MaxWidth * MaxHeight);
	int32_t WeaveWidths[MaxHeight] = {}; //Of each line, 0: empty
	int32_t LineWidths[MaxHeight] = {};
	int LineCount = 0;
	bool IsFieldMissing = true; //Weave doesn't have the other half of an interlaced picture
	int FullHeightDelay = 0; //PAL: number of frames until the borders are removed

	//Position of the picture in the signal, for the light guns
	int WindowLeft = 0;
	int WindowTop = 16;
	bool IsInterlaced = false;

	//Only while the engine is used by another console
	std::vector<uint8_t> StoredState;
	std::vector<uint8_t> StoredCards[2];
	std::vector<PsxAddress> StoredFrozenBytes;
	bool StoredCardWritten = false;

	bool Load();
	bool Activate();
	void Suspend();
	bool HasSameConsole(const Impl& other);
	void ApplySettings();
	void SetEngineHost();
	bool SelectDisc(const std::string& path);
	void SelectDevice(int device, PsxDeviceType type);
	std::string FindDisc(const std::string& name);

	void UpdatePicture(const PsxEngine::Frame& frame, PsxFrame& out);
	void DrawLine(int y, int width, const uint32_t* pixels);

	bool WriteState(std::vector<uint8_t>& out);
	bool ReadState(const uint8_t* data, uint32_t size);
	std::vector<uint8_t> ReadCard(int slot);
	void WriteCard(int slot, const std::vector<uint8_t>& data);
	bool TakeCardWritten();
};

//The console that is in the engine, and the one that is running a frame
static PsxCore::Impl* activeCore = nullptr;
static std::atomic<PsxCore::Impl*> runningCore { nullptr };
static std::recursive_timed_mutex engineMutex;

//Data read by the engine: one block for each device
static uint8_t deviceData[PsxInput::DeviceCount][16];

class PsxEngineLock
{
private:
	bool _isLocked = false;
	bool _hasAccess = false;

public:
	PsxEngineLock(const PsxCore::Impl* core)
	{
		for(int i = 0; i < 500 && !_hasAccess; i++) {
			_isLocked = engineMutex.try_lock_for(std::chrono::milliseconds(10));
			//The debugger can stop a console in the middle of a frame: other threads can use this console then
			_hasAccess = _isLocked || runningCore == core;
		}
	}

	~PsxEngineLock()
	{
		if(_isLocked) {
			engineMutex.unlock();
		}
	}

	bool HasAccess() { return _hasAccess; }
};

static void LogMessage(void* context, bool isError, const char* message)
{
	((PsxCore::Impl*)context)->Host->ProcessLogMessage(isError, message);
}

static uint8_t ProcessInstruction(void* context, uint32_t pc, uint32_t opCode)
{
	return ((PsxCore::Impl*)context)->Host->ProcessInstruction(pc, opCode);
}

static void ProcessInstructionCount(void* context, uint32_t pc, uint32_t count)
{
	((PsxCore::Impl*)context)->Host->ProcessInstructionCount(pc, count);
}

static void ProcessInterrupt(void* context, uint32_t returnAddress, uint32_t address)
{
	((PsxCore::Impl*)context)->Host->ProcessInterrupt(returnAddress, address);
}

static uint32_t ProcessRead(void* context, uint32_t addr, uint32_t value, uint8_t size, bool isDma)
{
	((PsxCore::Impl*)context)->Host->ProcessRead(addr, value, size, isDma);
	return value;
}

static uint32_t ProcessWrite(void* context, uint32_t addr, uint32_t value, uint8_t size, bool isDma)
{
	((PsxCore::Impl*)context)->Host->ProcessWrite(addr, value, size, isDma);
	return value;
}

static std::filesystem::path ToPath(const std::string& path)
{
	return std::filesystem::u8path(path);
}

static std::string ToString(const std::filesystem::path& path)
{
	auto text = path.u8string();
	return std::string(text.begin(), text.end());
}

static std::string GetFileName(const std::string& path)
{
	return ToString(ToPath(path).filename());
}

PsxCore::PsxCore()
{
	_impl.reset(new Impl());
}

PsxCore::~PsxCore()
{
	std::lock_guard<std::recursive_timed_mutex> lock(engineMutex);
	if(activeCore == _impl.get()) {
		PsxEngine::Unload();
		PsxEngine::SetHost({});
		activeCore = nullptr;
	}
}

std::vector<std::string> PsxCore::GetDiscList(const std::string& path)
{
	return DiscList::GetDiscs(path);
}

std::unique_ptr<PsxCore> PsxCore::Create(IPsxCoreHost* host, const PsxSettings& settings)
{
	std::unique_ptr<PsxCore> core(new PsxCore());
	Impl* impl = core->_impl.get();
	impl->Host = host;
	impl->Settings = settings;

	PsxEngineLock lock(impl);
	if(!lock.HasAccess()) {
		host->ProcessLogMessage(true, "Another PlayStation game is stopped in the debugger.");
		return nullptr;
	}

	if(activeCore) {
		activeCore->Suspend();
		PsxEngine::Unload();
		activeCore = nullptr;
	}
	if(!impl->Load()) {
		PsxEngine::Unload();
		PsxEngine::SetHost({});
		return nullptr;
	}

	activeCore = impl;
	return core;
}

void PsxCore::Impl::SetEngineHost()
{
	PsxEngine::Host host = {};
	host.Context = this;
	host.Log = LogMessage;
	host.ProcessInstruction = ::ProcessInstruction;
	host.ProcessInstructionCount = ::ProcessInstructionCount;
	host.ProcessInterrupt = ::ProcessInterrupt;
	host.ProcessRead = ::ProcessRead;
	host.ProcessWrite = ::ProcessWrite;
	PsxEngine::SetHost(host);
}

//Turns the console on
bool PsxCore::Impl::Load()
{
	SetEngineHost();

	std::string disc = Settings.DiscPath;
	if(DiscList::IsListFile(disc)) {
		std::vector<std::string> discs = GetDiscList(disc);
		if(discs.empty()) {
			return false;
		}
		disc = discs[0];
	}

	PsxEngine::Options options = {};
	options.DiscPath = disc;
	options.Bios = &Settings.Bios;
	options.Region = Settings.Region;
	options.SkipIntro = Settings.SkipIntro;
	if(!PsxEngine::Load(options, DiscInfo, IsPal)) {
		return false;
	}

	Disc = disc;
	memset(deviceData, 0, sizeof(deviceData));
	for(int i = 0; i < PsxInput::DeviceCount; i++) {
		PsxDeviceType type = Devices[i];
		Devices[i] = PsxDeviceType::None;
		PsxEngine::SetDevice(i, PsxDeviceType::None, deviceData[i]);
		SelectDevice(i, type);
	}
	ApplySettings();
	return true;
}

void PsxCore::Impl::ApplySettings()
{
	PsxEngine::SetCheats(Cheats);
	for(int i = 0; i < 2; i++) {
		PsxEngine::SetMemoryCardConnected(i, IsCardConnected[i]);
	}
}

//The engine can be given to another console without starting it again: only the state changes
bool PsxCore::Impl::HasSameConsole(const Impl& other)
{
	const PsxSettings& a = Settings;
	const PsxSettings& b = other.Settings;
	return a.DiscPath == b.DiscPath && a.Region == b.Region && a.SkipIntro == b.SkipIntro && a.Bios == b.Bios;
}

//Keeps everything that is in the engine, so that another console can use it
void PsxCore::Impl::Suspend()
{
	StoredState.clear();
	WriteState(StoredState);
	StoredCardWritten = TakeCardWritten();
	StoredCards[0] = ReadCard(0);
	StoredCards[1] = ReadCard(1);

	StoredFrozenBytes.clear();
	std::vector<uint8_t> frozen;
	for(int id = 1; id < (int)PsxMemoryId::Count; id++) {
		uint32_t size;
		if(PsxEngine::GetMemory((PsxMemoryId)id, size)) {
			frozen.resize(size);
			PsxEngine::GetFrozen((PsxMemoryId)id, 0, size, (bool*)frozen.data());
			for(uint32_t i = 0; i < size; i++) {
				if(frozen[i]) {
					StoredFrozenBytes.push_back({ (int32_t)i, (PsxMemoryId)id });
				}
			}
		}
	}
	PsxEngine::ClearDebugger();
}

//Puts this console in the engine
bool PsxCore::Impl::Activate()
{
	if(activeCore == this) {
		return true;
	}

	bool isLoaded = false;
	if(activeCore) {
		Impl* previous = activeCore;
		previous->Suspend();
		activeCore = nullptr;
		if(HasSameConsole(*previous)) {
			isLoaded = true;
			SetEngineHost();
			memcpy(Devices, previous->Devices, sizeof(Devices));
			Disc = previous->Disc;
			ApplySettings();
		} else {
			PsxEngine::Unload();
		}
	}

	if(!isLoaded && !Load()) {
		return false;
	}

	activeCore = this;
	Host->ProcessMemoryMoved();
	for(int i = 0; i < 2; i++) {
		WriteCard(i, StoredCards[i]);
	}
	if(!ReadState(StoredState.data(), (uint32_t)StoredState.size())) {
		Host->ProcessLogMessage(true, "The game can't continue.");
	}
	PsxEngine::WasMemoryCardWritten();
	StoredState.clear();
	StoredState.shrink_to_fit();
	for(PsxAddress& address : StoredFrozenBytes) {
		PsxEngine::SetFrozen(address.Memory, address.Offset, 1, true);
	}
	StoredFrozenBytes.clear();
	return true;
}

bool PsxCore::IsPal()
{
	return _impl->IsPal;
}

double PsxCore::GetFps()
{
	bool isPalSignal = _impl->IsPal;
	bool isInterlaced = false;
	if(activeCore == _impl.get()) {
		PsxEngine::GetVideoMode(isPalSignal, isInterlaced);
	}
	const double clockRate = _impl->IsPal ? 53203425.0 : 53693181.818;
	const double line = isPalSignal ? 3405.0 : 3412.5;
	const double lineCount = isPalSignal ? (isInterlaced ? 312.5 : 314.0) : (isInterlaced ? 262.5 : 263.0);
	return clockRate / (line * lineCount);
}

uint64_t PsxCore::GetClock()
{
	return _impl->Clock + (activeCore == _impl.get() ? PsxEngine::GetFrameClocks() : 0);
}

void PsxCore::GetScreenPosition(uint32_t& line, uint32_t& clock)
{
	line = 0;
	clock = 0;
	if(activeCore == _impl.get()) {
		PsxEngine::GetScreenPosition(line, clock);
	}
}

const PsxDiscInfo& PsxCore::GetDiscInfo()
{
	return _impl->DiscInfo;
}

void PsxCore::Impl::SelectDevice(int device, PsxDeviceType type)
{
	if(Devices[device] != type) {
		Devices[device] = type;
		memset(deviceData[device], 0, sizeof(deviceData[device]));
		PsxEngine::SetDevice(device, type, deviceData[device]);
	}
}

//Clocks of a pixel, from the width of the line
static int GetPixelClocks(int lineWidth)
{
	switch(lineWidth) {
		case 280: return 10;
		case 350: return 8;
		case 400: return 7;
		case 560: return 5;
		case 700: return 4;
		default: return 0;
	}
}

static void WriteDeviceData(uint8_t* data, const PsxDeviceInput& input, const PsxCore::Impl& core)
{
	auto write16 = [&](int offset, uint32_t value) {
		data[offset] = (uint8_t)value;
		data[offset + 1] = (uint8_t)(value >> 8);
	};

	switch(input.Type) {
		case PsxDeviceType::None: break;
		case PsxDeviceType::ControlPad: write16(0, input.Buttons & ~(PsxButtons::L3 | PsxButtons::R3)); break;

		case PsxDeviceType::DualShock:
			//The buttons of the sticks don't work without them
			write16(0, (data[2] & 0x02) ? input.Buttons : input.Buttons & ~(PsxButtons::L3 | PsxButtons::R3));
			data[2] = (data[2] & 0x02) | ((input.Buttons & PsxButtons::Analog) ? 0x01 : 0);
			write16(3, input.RightX * 257);
			write16(5, input.RightY * 257);
			write16(7, input.LeftX * 257);
			write16(9, input.LeftY * 257);
			break;

		case PsxDeviceType::Mouse:
			write16(0, (uint32_t)std::clamp(input.X, -255, 255));
			write16(2, (uint32_t)std::clamp(input.Y, -255, 255));
			data[4] = ((input.Buttons & PsxButtons::MouseRight) ? 1 : 0) | ((input.Buttons & PsxButtons::MouseLeft) ? 2 : 0);
			break;

		case PsxDeviceType::NeGcon:
			write16(0, input.Buttons & 0x38F8);
			write16(2, input.Twist * 257);
			for(int i = 0; i < 3; i++) {
				write16(4 + i * 2, input.Pressure[i] * 257);
			}
			break;

		case PsxDeviceType::GunCon:
		case PsxDeviceType::Justifier: {
			int x = -16384;
			int y = -16384;
			if(!input.Offscreen) {
				//2560 clocks: a line of the picture without borders
				const int width = std::max(1, input.PictureWidth);
				const int height = std::max(1, input.PictureHeight);
				const int lineCount = core.LineCount > 0 ? core.LineCount >> (core.IsInterlaced ? 1 : 0) : 240;
				x = core.WindowLeft + (input.X * 2 + 1) * 2560 / (width * 2);
				y = core.WindowTop + input.Y * lineCount / height;
			}
			write16(0, (uint16_t)(int16_t)x);
			write16(2, (uint16_t)(int16_t)y);
			//When the gun doesn't point to the picture, the trigger is a shot outside of it (reload)
			const bool trigger = (input.Buttons & PsxButtons::Trigger) != 0;
			data[4] = (trigger ? (input.Offscreen ? 8 : 1) : 0) | ((input.Buttons & PsxButtons::GunA) ? 2 : 0) | ((input.Buttons & PsxButtons::GunB) ? 4 : 0);
			break;
		}
	}
}

void PsxCore::Impl::DrawLine(int y, int width, const uint32_t* pixels)
{
	memcpy(Weave.data() + y * MaxWidth, pixels, width * sizeof(uint32_t));
	WeaveWidths[y] = width;
}

//Average of 2 pixels
static uint32_t MixPixels(uint32_t a, uint32_t b)
{
	return (a & b) + (((a ^ b) & 0xFEFEFE) >> 1);
}

static bool IsDifferent(uint32_t a, uint32_t b)
{
	auto difference = [&](int shift) { return abs((int)((a >> shift) & 0xFF) - (int)((b >> shift) & 0xFF)); };
	return difference(0) + difference(8) + difference(16) > 24;
}

//Takes the picture without its borders, and puts both halves of interlaced pictures together
void PsxCore::Impl::UpdatePicture(const PsxEngine::Frame& frame, PsxFrame& out)
{
	const int fieldShift = frame.Interlaced ? 1 : 0;
	const PsxEngine::DisplayArea area = PsxEngine::GetDisplayArea();
	const int signalLines = frame.LineCount >> fieldShift;

	//Horizontally: 2560 clocks (320 pixels of 8 clocks). They start at the same place in nearly all of the games.
	static constexpr int VisibleClocks = 2560;
	const int areaWidth = area.Right - area.Left;
	const bool isWide = areaWidth > VisibleClocks + 80 && area.Right <= 4096;
	int left = IsPal ? 628 : 608;
	if(!isWide && areaWidth > 0 && areaWidth <= VisibleClocks + 80) {
		if(area.Left < left) {
			left = std::max(area.Left, left - 100);
		} else if(area.Right > left + VisibleClocks) {
			left = std::min(area.Right - VisibleClocks, left + 100);
		}
	}

	//Vertically: PAL games rarely use the 288 lines. The borders only come back after some time, for the games that move the picture.
	int firstLine = 0;
	int lineCount = signalLines;
	if(signalLines == 288) {
		static constexpr int Top = 35;
		if(area.Top < Top || area.Bottom > Top + 256) {
			FullHeightDelay = 300;
		} else if(FullHeightDelay > 0) {
			FullHeightDelay--;
		}
		if(FullHeightDelay == 0) {
			firstLine = Top - frame.FirstLine;
			lineCount = 256;
		}
	}

	if(LineCount != lineCount << fieldShift || IsInterlaced != frame.Interlaced) {
		IsFieldMissing = true;
	}
	LineCount = lineCount << fieldShift;
	IsInterlaced = frame.Interlaced;
	WindowLeft = left - area.FirstClock + 7 * 8;
	WindowTop = frame.FirstLine + firstLine;

	const PsxDeinterlaceMode mode = IsFieldMissing && DeinterlaceMode != PsxDeinterlaceMode::Bob ? PsxDeinterlaceMode::Bob : DeinterlaceMode;
	const bool isBlend = frame.Interlaced && mode == PsxDeinterlaceMode::Blend;
	std::vector<uint8_t> isMoving;
	if(isBlend) {
		isMoving.resize(lineCount * MaxWidth);
	}

	for(int y = 0; y < lineCount; y++) {
		const int source = ((y + firstLine) << fieldShift) + (frame.Interlaced ? frame.Field : 0);
		const int target = (y << fieldShift) + (frame.Interlaced ? frame.Field : 0);
		const int pixelClocks = GetPixelClocks(frame.LineWidths[source]);
		if(!pixelClocks) {
			WeaveWidths[target] = 0;
			continue;
		}

		//See hmc_to_visible in gpu.cpp
		int width = frame.LineWidths[source];
		int offset = 0;
		if(!isWide) {
			const int fullWidth = width;
			width = pixelClocks == 7 ? 368 : VisibleClocks / pixelClocks;
			offset = left / pixelClocks - area.FirstClock / pixelClocks + 7 - (pixelClocks == 7 ? 1 : 0);
			offset = std::clamp(offset, 0, fullWidth - width);
		}
		const uint32_t* pixels = frame.Pixels + source * frame.Pitch + offset;
		if(isBlend) {
			//Compare with the same half of the picture 2 frames ago
			const uint32_t* previous = Weave.data() + target * MaxWidth;
			const bool isOtherMode = WeaveWidths[target] != width;
			for(int x = 0; x < width; x++) {
				isMoving[y * MaxWidth + x] = isOtherMode || IsDifferent(pixels[x], previous[x]);
			}
		}
		DrawLine(target, width, pixels);
		if(frame.Interlaced && mode == PsxDeinterlaceMode::Bob) {
			DrawLine(target ^ 1, width, pixels);
		}
	}
	IsFieldMissing = false;

	out.Pixels = Weave.data();
	memcpy(LineWidths, WeaveWidths, sizeof(LineWidths));
	if(isBlend) {
		Picture = Weave;
		for(int y = 0; y < lineCount; y++) {
			//Lines of the other half: between two lines that were just drawn
			const int target = (y << 1) + (frame.Field ^ 1);
			const int above = frame.Field ? y - 1 : y;
			const int below = std::min(lineCount - 1, above + 1);
			const int first = std::max(0, above);
			const uint32_t* a = Weave.data() + ((first << 1) + frame.Field) * MaxWidth;
			const uint32_t* b = Weave.data() + ((below << 1) + frame.Field) * MaxWidth;
			uint32_t* pixels = Picture.data() + target * MaxWidth;
			const int width = WeaveWidths[(first << 1) + frame.Field];
			const bool isOtherMode = WeaveWidths[target] != width;
			LineWidths[target] = width;
			for(int x = 0; x < width; x++) {
				if(isOtherMode || isMoving[first * MaxWidth + x] || isMoving[below * MaxWidth + x]) {
					pixels[x] = MixPixels(a[x], b[x]);
				}
			}
		}
		out.Pixels = Picture.data();
	}

	out.Pitch = MaxWidth;
	out.Height = LineCount;
	out.Interlaced = frame.Interlaced;
	out.LineWidths = LineWidths;
	out.Width = 0;
	for(int y = 0; y < LineCount; y++) {
		out.Width = std::max(out.Width, LineWidths[y]);
	}
	if(out.Width == 0) {
		out.Width = 320;
	}
}

bool PsxCore::RunFrame(const PsxInput& input, PsxFrame& frame)
{
	PsxEngineLock lock(_impl.get());
	if(!lock.HasAccess() || !_impl->Activate()) {
		return false;
	}

	for(int i = 0; i < PsxInput::DeviceCount; i++) {
		_impl->SelectDevice(i, input.Devices[i].Type);
		WriteDeviceData(deviceData[i], input.Devices[i], *_impl);
	}

	runningCore = _impl.get();
	PsxEngine::Frame engineFrame = {};
	while(!PsxEngine::RunFrame(engineFrame, input.Devices[0].Buttons)) {
		//The debugger has loaded a state: run the rest of the state's frame
	}
	runningCore = nullptr;

	_impl->Clock += engineFrame.Clocks;
	_impl->UpdatePicture(engineFrame, frame);
	frame.Audio = engineFrame.Audio;
	frame.AudioCount = engineFrame.AudioCount;
	for(int i = 0; i < PsxInput::DeviceCount; i++) {
		if(_impl->Devices[i] == PsxDeviceType::DualShock) {
			frame.Rumble[i][0] = deviceData[i][11];
			frame.Rumble[i][1] = deviceData[i][12];
			frame.AnalogMode[i] = (deviceData[i][2] & 0x02) != 0;
		}
	}
	return true;
}

void PsxCore::Reset()
{
	PsxEngineLock lock(_impl.get());
	if(lock.HasAccess() && _impl->Activate()) {
		PsxEngine::Reset();
	}
}

void PsxCore::SetVideoOptions(PsxDeinterlaceMode deinterlaceMode)
{
	_impl->DeinterlaceMode = deinterlaceMode;
}

std::string PsxCore::GetDisc()
{
	return _impl->Disc;
}

bool PsxCore::Impl::SelectDisc(const std::string& path)
{
	if(path != Disc && !DiscInfo.IsProgram) {
		if(!PsxEngine::SetDisc(path)) {
			return false;
		}
		Disc = path;
	}
	return true;
}

bool PsxCore::SetDisc(const std::string& path)
{
	PsxEngineLock lock(_impl.get());
	return lock.HasAccess() && _impl->Activate() && _impl->SelectDisc(path);
}

uint8_t* PsxCore::GetMemory(PsxMemoryId id, uint32_t& size)
{
	size = 0;
	return activeCore == _impl.get() ? PsxEngine::GetMemory(id, size) : nullptr;
}

uint8_t PsxCore::ReadMemory(PsxMemoryId id, uint32_t offset)
{
	uint32_t size = 0;
	uint8_t* memory = GetMemory(id, size);
	return memory && offset < size ? memory[offset] : 0;
}

void PsxCore::WriteMemory(PsxMemoryId id, uint32_t offset, uint8_t value)
{
	if(activeCore == _impl.get()) {
		PsxEngine::WriteMemory(id, offset, value);
	}
}

void PsxCore::SetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool frozen)
{
	if(activeCore == _impl.get()) {
		PsxEngine::SetFrozen(id, offset, count, frozen);
	}
}

void PsxCore::GetFrozen(PsxMemoryId id, uint32_t offset, uint32_t count, bool* out)
{
	if(activeCore == _impl.get()) {
		PsxEngine::GetFrozen(id, offset, count, out);
	} else {
		memset(out, 0, count * sizeof(bool));
	}
}

void PsxCore::SetHooks(bool instructions, bool accesses)
{
	PsxEngineLock lock(_impl.get());
	if(lock.HasAccess() && _impl->Activate()) {
		PsxEngine::SetHooks(instructions, accesses);
	}
}

PsxRegisters PsxCore::GetRegisters(bool withGte)
{
	return activeCore == _impl.get() ? PsxEngine::GetRegisters(withGte) : PsxRegisters();
}

uint32_t PsxCore::GetRegister(int id)
{
	return activeCore == _impl.get() ? PsxEngine::GetRegister(id) : 0;
}

uint8_t PsxCore::GetInstructionIndex()
{
	return activeCore == _impl.get() ? PsxEngine::GetInstructionIndex() : 0;
}

uint32_t PsxCore::GetInstructionAddress()
{
	return activeCore == _impl.get() ? PsxEngine::GetInstructionAddress() : 0;
}

void PsxCore::NeedInstructions()
{
	if(activeCore == _impl.get()) {
		PsxEngine::NeedInstructions();
	}
}

void PsxCore::ForgetInstructions()
{
	if(activeCore == _impl.get()) {
		PsxEngine::ForgetInstructions();
	}
}

uint32_t PsxCore::GetProgramCounter()
{
	return activeCore == _impl.get() ? PsxEngine::GetProgramCounter() : 0;
}

void PsxCore::SetRegisters(const PsxRegisters& regs)
{
	if(activeCore == _impl.get()) {
		PsxEngine::SetRegisters(regs);
	}
}

void PsxCore::SetProgramCounter(uint32_t addr)
{
	if(activeCore == _impl.get()) {
		PsxEngine::SetProgramCounter(addr);
	}
}

bool PsxCore::IsFrameAborted()
{
	return activeCore == _impl.get() && PsxEngine::IsFrameAborted();
}

//---- Memory cards ----

std::vector<uint8_t> PsxCore::Impl::ReadCard(int slot)
{
	if(activeCore != this) {
		return StoredCards[slot];
	}
	uint32_t size = 0;
	const uint8_t* data = PsxEngine::GetMemory(slot == 0 ? PsxMemoryId::MemoryCard1 : PsxMemoryId::MemoryCard2, size);
	return data ? std::vector<uint8_t>(data, data + size) : std::vector<uint8_t>();
}

void PsxCore::Impl::WriteCard(int slot, const std::vector<uint8_t>& data)
{
	if(activeCore == this && data.size() == MemoryCardSize) {
		PsxEngine::SetMemoryCard(slot, data.data());
	}
}

bool PsxCore::Impl::TakeCardWritten()
{
	bool written = StoredCardWritten;
	StoredCardWritten = false;
	if(activeCore == this) {
		written |= PsxEngine::WasMemoryCardWritten();
	}
	return written;
}

std::vector<uint8_t> PsxCore::GetMemoryCard(int slot)
{
	return _impl->ReadCard(slot);
}

void PsxCore::SetMemoryCard(int slot, const std::vector<uint8_t>& data)
{
	_impl->WriteCard(slot, data);
}

void PsxCore::SetMemoryCardConnected(int slot, bool connected)
{
	if(_impl->IsCardConnected[slot] != connected) {
		PsxEngineLock lock(_impl.get());
		_impl->IsCardConnected[slot] = connected;
		if(lock.HasAccess() && activeCore == _impl.get()) {
			PsxEngine::SetMemoryCardConnected(slot, connected);
		}
	}
}

bool PsxCore::WasMemoryCardWritten()
{
	return _impl->TakeCardWritten();
}

void PsxCore::SetCheats(const std::vector<Cheat>& cheats)
{
	PsxEngineLock lock(_impl.get());
	_impl->Cheats = cheats;
	if(lock.HasAccess() && activeCore == _impl.get()) {
		_impl->ApplySettings();
	}
}

//---- States: a header with what isn't in the engine's state, then the engine's state ----

static constexpr uint32_t StateVersion = 2; //2: InstructionIndex

bool PsxCore::Impl::WriteState(std::vector<uint8_t>& out)
{
	const size_t start = out.size();
	const std::string discName = GetFileName(Disc);
	auto write = [&](uint64_t value, int size) {
		for(int i = 0; i < size; i++) {
			out.push_back((uint8_t)(value >> (i * 8)));
		}
	};

	std::vector<uint8_t> state;
	state.reserve(0x400000);
	PsxEngine::Position position = {};
	if(!PsxEngine::SaveState(state, position)) {
		return false;
	}

	out.reserve(start + state.size() + 512);
	write(StateVersion, 4);
	write(PsxEngine::GetBiosId(), 4);
	write(Clock, 8);
	write(position.IsInFrame, 1);
	write(position.IsPictureStarted, 1);
	write(position.FrameClocks, 8);
	write(position.InstructionIndex, 1);
	for(PsxDeviceType device : Devices) {
		write((uint64_t)device, 1);
	}
	write(discName.size(), 2);
	out.insert(out.end(), discName.begin(), discName.end());
	write(state.size(), 4);
	out.insert(out.end(), state.begin(), state.end());
	return true;
}

std::string PsxCore::Impl::FindDisc(const std::string& name)
{
	if(name.empty() || GetFileName(Disc) == name) {
		return name.empty() ? "" : Disc;
	}
	for(const std::string& disc : GetDiscList(Settings.DiscPath)) {
		if(GetFileName(disc) == name) {
			return disc;
		}
	}
	return ToString(ToPath(Settings.DiscPath).parent_path() / ToPath(name));
}

bool PsxCore::Impl::ReadState(const uint8_t* data, uint32_t size)
{
	const uint8_t* end = data + size;
	bool isValid = true;
	auto read = [&](int count) {
		uint64_t value = 0;
		if(end - data < count) {
			isValid = false;
			return value;
		}
		for(int i = 0; i < count; i++) {
			value |= (uint64_t)*(data++) << (i * 8);
		}
		return value;
	};

	const uint32_t version = (uint32_t)read(4);
	if(version == 0 || version > StateVersion) {
		return false;
	}
	if((uint32_t)read(4) != PsxEngine::GetBiosId()) {
		Host->ProcessLogMessage(true, "This state was saved with another BIOS.");
		return false;
	}
	const uint64_t clock = read(8);
	PsxEngine::Position position = {};
	position.IsInFrame = (uint8_t)read(1);
	position.IsPictureStarted = (uint8_t)read(1);
	position.FrameClocks = read(8);
	position.InstructionIndex = version >= 2 ? (uint8_t)read(1) : 0;
	PsxDeviceType devices[PsxInput::DeviceCount];
	for(PsxDeviceType& device : devices) {
		device = (PsxDeviceType)std::min<uint64_t>(read(1), (uint64_t)PsxDeviceType::Justifier);
	}
	const uint32_t nameSize = (uint32_t)read(2);
	if(!isValid || (uint32_t)(end - data) < nameSize) {
		return false;
	}
	const std::string discName((const char*)data, nameSize);
	data += nameSize;
	const uint32_t stateSize = (uint32_t)read(4);
	if(!isValid || (uint32_t)(end - data) != stateSize) {
		return false;
	}

	if(!SelectDisc(FindDisc(discName))) {
		Host->ProcessLogMessage(true, ("Disc not found: " + discName).c_str());
	}

	//The engine only loads the state of a device when it's connected
	for(int i = 0; i < PsxInput::DeviceCount; i++) {
		SelectDevice(i, devices[i]);
	}

	if(!PsxEngine::LoadState(data, stateSize, position)) {
		return false;
	}
	Clock = clock;
	IsFieldMissing = true;
	PsxEngine::RefreshFrozen();
	return true;
}

bool PsxCore::SaveState(std::vector<uint8_t>& out)
{
	PsxEngineLock lock(_impl.get());
	if(activeCore == _impl.get()) {
		return lock.HasAccess() && _impl->WriteState(out);
	}
	out.insert(out.end(), _impl->StoredState.begin(), _impl->StoredState.end());
	return true;
}

bool PsxCore::LoadState(const uint8_t* data, uint32_t size)
{
	PsxEngineLock lock(_impl.get());
	return lock.HasAccess() && _impl->Activate() && _impl->ReadState(data, size);
}
