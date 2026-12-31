//This project's code that needs what is private in psx.cpp (which includes this file at its end, see patches/mesen.patch): starts the
//console, runs it, and saves its state. It takes the place of the functions of psx.cpp for Mednafen's own application.

//Macros of Mednafen's types.h, which are functions of the standard library
#undef _
#undef gettext
#undef dgettext
#undef dcgettext

#include <filesystem>
#include <fstream>
#include "PsxEngine.h"
#include "PsxDebug.h"
#include "PsxDisc.h"
#include "PsxState.h"
#include "../../BeetleSaturn/src/libretro-common/include/encodings/rzstd.h"
#include "../OpenBios/openbios.bin.h"

using namespace MDFN_IEN_PSX;

#include "PsxDebug.inc"

static_assert(OPENBIOS_BYTES == PsxCore::BiosSize);
static_assert(PsxCore::ClockRate == 44100 * 768);

//---- What Mednafen's other files expect ----

static void LogMessage(bool isError, const std::string& message)
{
	if(host.Log) {
		host.Log(host.Context, isError, message.c_str());
	}
}

namespace Mednafen
{
	void MDFN_Notify(MDFN_NoticeType t, const char* format, ...) noexcept
	{
		char message[1024];
		va_list args;
		va_start(args, format);
		vsnprintf(message, sizeof(message), format, args);
		va_end(args);
		LogMessage(false, message);
	}

	MDFN_Surface::MDFN_Surface() {}
	MDFN_Surface::~MDFN_Surface() {}

	//Descriptions of the controllers for Mednafen's application
	IDIISG::IDIISG() {}
	IDIISG::IDIISG(std::initializer_list<InputDeviceInputInfoStruct>) {}
	const IDIISG IDII_Empty;

	//Only used by functions that are never called
	MDFN_Error::MDFN_Error(int, const char*, ...) noexcept : errno_code(0), error_message(nullptr) {}
	MDFN_Error::MDFN_Error(const MDFN_Error&) noexcept : errno_code(0), error_message(nullptr) {} //Windows needs it for "throw"
	MDFN_Error::~MDFN_Error() noexcept {}
	const char* MDFN_Error::what() const noexcept { return "Error"; }
	int MDFN_Error::GetErrno() const noexcept { return errno_code; }
	std::string MDFN_strhumesc(const std::string& text) { return text; }
}

//---- The console ----

//The picture is written after 32 empty pixels: see drxbo in gpu.cpp
static constexpr int PictureOffset = 32;
static constexpr int SurfaceWidth = 768;
static constexpr int SurfaceHeight = 576;
static constexpr unsigned StateVersion = 0x00103201; //Version of Mednafen: MEDNAFEN_VERSION_NUMERIC
static constexpr int VisibleClocks = 2800; //Of a line, for the graphics chip: HVisMax in gpu.cpp

static uint32 pixels[SurfaceWidth * SurfaceHeight];
static int32 lineWidths[SurfaceHeight];
static int16 audioBuffer[4096 * 2];
static MDFN_Surface surface;
static EmulateSpecStruct frameSpec;
static bool isFirstFrame = true;

static std::vector<std::unique_ptr<PsxDisc>> discs; //Those that were already opened
static bool isPalConsole = false;
static uint32 biosId = 0;
static char discRegion[5] = {}; //SCEI, SCEA or SCEE: the BIOS only starts the discs of its own region

static uint64 savedCardCount[2] = {};
static std::vector<PsxCore::Cheat> cheats;

static const char* GetRegionName(PsxRegion region)
{
	switch(region) {
		case PsxRegion::Japan: return "SCEI";
		case PsxRegion::Europe: return "SCEE";
		default: return "SCEA";
	}
}

void PsxEngine::SetHost(const Host& newHost)
{
	host = newHost;
}

PsxBiosInfo PsxCore::GetBiosInfo(const std::vector<uint8_t>& bios)
{
	PsxBiosInfo info;
	if(bios.size() != BiosSize) {
		return info;
	}

	const sha256_digest hash = sha256(bios.data(), bios.size());
	for(auto const& entry : BIOS_DB) {
		if(entry.sd == hash) {
			info.IsBios = !entry.bad;
			info.Version = entry.version;
			info.Region = entry.region == REGION_JP ? PsxRegion::Japan : (entry.region == REGION_EU ? PsxRegion::Europe : PsxRegion::NorthAmerica);
			return info;
		}
	}

	//Other versions: "System ROM Version 4.5 05/25/00 A", or "PS-X Realtime Kernel"
	const std::string text((const char*)bios.data(), bios.size());
	info.IsBios = text.find("PS-X Realtime Kernel") != std::string::npos || text.find("Sony Computer Entertainment Inc") != std::string::npos;
	const size_t version = text.find("System ROM Version ");
	if(version != std::string::npos) {
		const std::string line = text.substr(version + 19, text.find('\0', version) - version - 19);
		info.Version = line.substr(0, line.find(' '));
		switch(line.empty() ? 'A' : line.back()) {
			case 'J': info.Region = PsxRegion::Japan; break;
			case 'E': info.Region = PsxRegion::Europe; break;
		}
	} else if(info.IsBios) {
		info.Region = PsxRegion::Japan; //The first version has no text
	}
	return info;
}

//The place where the BIOS calls its shell (the animation, and the menu without a disc). Same address in all of Sony's versions. In
//OpenBIOS, it is in another place in each version: it is found by its shape, like in Beetle PSX (libretro.c, find_bios_shell_call).
//Returns 0 when it isn't found.
static uint32 FindShellCall()
{
	static const char banner[] = "PS-X Realtime Kernel OpenBios";
	const uint8_t* bios = BIOSROM->data8;
	if(std::search(bios, bios + PsxCore::BiosSize, banner, banner + sizeof(banner) - 1) == bios + PsxCore::BiosSize) {
		return 0x6990;
	}

	uint32 result = 0;
	for(uint32 offset = 0; offset + 8 <= PsxCore::BiosSize; offset += 4) {
		//startShell(7): "li a0,7; jal startShell", and this function jumps to the shell at $80030000
		const uint32 call = BIOSROM->ReadU32(offset + 4);
		if(BIOSROM->ReadU32(offset) != 0x24040007 || (call >> 26) != 3) {
			continue;
		}
		const uint32 function = ((call & 0x03FFFFFF) << 2) - 0x0FC00000;
		bool isShell = false;
		for(uint32 i = function; i < function + 256 && i + 4 <= PsxCore::BiosSize; i += 4) {
			const uint32 instruction = BIOSROM->ReadU32(i);
			if((instruction & 0xFFE0FFFF) == 0x3C008003) {
				isShell = true; //lui rt,$8003
			} else if(isShell && (instruction & 0xFC1FFFFF) == 0x00000008 && (instruction >> 21) != 31) {
				if(result) {
					return 0;
				}
				result = offset + 4; //jr, but not to ra
				break;
			}
		}
	}
	return result;
}

//Programs (PS-X EXE): the BIOS calls a small program in the memory of the parallel port instead of its shell, which copies the program to
//the RAM and starts it. The program is after the first 64 KB of this memory.
static void InstallProgram(const std::vector<uint8_t>& file, uint32 shellCall)
{
	auto getHeader = [&](int offset) { return MDFN_de32lsb(&file[offset]); };
	const uint32 start = getHeader(0x10);
	const uint32 globalPointer = getHeader(0x14);
	const uint32 target = getHeader(0x18);
	const uint32 clearTarget = getHeader(0x28);
	const uint32 clearSize = getHeader(0x2C);
	const uint32 stack = getHeader(0x30) ? getHeader(0x30) + getHeader(0x34) : 0x801FFFF0;

	TextMem.assign(file.begin() + 0x800, file.end());
	TextMem.resize((TextMem.size() + 3) & ~3);

	uint32 position = 0x1000;
	auto write = [&](uint32 instruction) {
		PIOMem->WriteU32(position, instruction);
		position += 4;
	};
	auto load = [&](int reg, uint32 value) {
		write((0x0F << 26) | (reg << 16) | (value >> 16)); //LUI
		write((0x0D << 26) | (reg << 21) | (reg << 16) | (value & 0xFFFF)); //ORI
	};
	auto jump = [&](int reg) {
		write((reg << 21) | 0x08); //JR
		write(0);
	};
	//Copies words from a0 (or $0) to a1, until a1 is a2
	auto copy = [&](bool isCopy) {
		const uint32 loop = position;
		if(isCopy) {
			write((0x23 << 26) | (4 << 21) | (8 << 16)); //LW t0,(a0)
			write((0x09 << 26) | (4 << 21) | (4 << 16) | 4); //ADDIU a0,a0,4
		}
		write((0x2B << 26) | (5 << 21) | ((isCopy ? 8 : 0) << 16)); //SW t0,(a1)
		write((0x09 << 26) | (5 << 21) | (5 << 16) | 4); //ADDIU a1,a1,4
		write((0x05 << 26) | (5 << 21) | (6 << 16) | (((int32)(loop - position - 4) >> 2) & 0xFFFF)); //BNE a1,a2,loop
		write(0);
	};

	//The BIOS looks for an expansion here
	PIOMem->WriteU32(0x0800, (31 << 21) | 0x08); //JR ra
	PIOMem->WriteU32(0x0804, 0);

	//Continue in the part of the memory that uses the cache
	load(2, 0x9F001010);
	jump(2);
	load(4, 0x9F010000);
	load(5, target);
	load(6, target + TextMem.size());
	copy(true);
	if(clearSize >= 4) {
		load(5, clearTarget);
		load(6, clearTarget + (clearSize & ~3));
		copy(false);
	}
	load(28, globalPointer);
	load(29, stack);
	load(2, start);
	//Fills the instruction cache: it may have what was there before the copy
	for(int i = 0; i < 1024; i++) {
		write(0);
	}
	jump(2);

	BIOSROM->WriteU32(shellCall, (3 << 26) | ((0xBF001000 >> 2) & 0x03FFFFFF)); //JAL
}

static bool ReadFile(const std::string& path, std::vector<uint8_t>& out, size_t maxSize)
{
	std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
	if(!file) {
		return false;
	}
	out.resize(maxSize);
	file.read((char*)out.data(), maxSize);
	out.resize((size_t)file.gcount());
	return true;
}

static bool IsProgram(const std::vector<uint8_t>& file)
{
	return file.size() > 0x800 && memcmp(file.data(), "PS-X EXE", 8) == 0;
}

bool PsxCore::ReadDiscInfo(const std::string& path, bool& isPsxDisc, PsxDiscInfo& info)
{
	isPsxDisc = false;
	info = {};
	const std::vector<std::string> list = GetDiscList(path);
	if(list.empty()) {
		return false;
	}

	std::vector<uint8_t> file;
	if(!ReadFile(list[0], file, 0x801)) {
		return false;
	}
	if(IsProgram(file)) {
		const std::string text((const char*)&file[0x4C], 0x80);
		isPsxDisc = true;
		info.IsProgram = true;
		info.EntryPoint = MDFN_de32lsb(&file[0x10]);
		info.Region = text.find("Europe") != std::string::npos ? PsxRegion::Europe : (text.find("Japan") != std::string::npos ? PsxRegion::Japan : PsxRegion::NorthAmerica);
		return true;
	}

	std::unique_ptr<PsxDisc> disc = PsxDisc::Open(list[0]);
	if(!disc) {
		return false;
	}
	isPsxDisc = disc->Identify(info);
	return true;
}

bool PsxEngine::Load(const Options& options, PsxDiscInfo& info, bool& isPal)
{
	Unload();

	std::vector<uint8_t> program;
	if(!ReadFile(options.DiscPath, program, 0x801)) {
		return false;
	}
	std::unique_ptr<PsxDisc> disc;
	if(IsProgram(program)) {
		ReadFile(options.DiscPath, program, 0x800 + 0x200000);
		bool isPsxDisc;
		PsxCore::ReadDiscInfo(options.DiscPath, isPsxDisc, info);
	} else {
		program.clear();
		disc = PsxDisc::Open(options.DiscPath);
		if(!disc || !disc->Identify(info)) {
			return false;
		}
	}

	const PsxRegion region = options.Region == PsxRegion::Auto ? info.Region : options.Region;
	isPalConsole = region == PsxRegion::Europe;
	isPal = isPalConsole;

	CPU = new PS_CPU();
	SPU = new PS_SPU();
	CDC = new PS_CDC();
	FIO = new FrontIO();
	GPU_Init(isPalConsole);
	DMA_Init();
	GPU.ShowHOverscan = true;
	GPU.CorrectAspect = true;
	GPU.HVis = VisibleClocks;
	GPU.HVisOffs = 0;

	FIO->SetAMCT(false, 0);
	for(int i = 0; i < 2; i++) {
		FIO->SetMultitap(i, false);
	}

	BIOSROM = new MultiAccessSizeMem<512 * 1024, false>();
	const bool hasBios = options.Bios && options.Bios->size() == PsxCore::BiosSize;
	if(hasBios) {
		memcpy(BIOSROM->data8, options.Bios->data(), PsxCore::BiosSize);
	} else {
		size_t size = 0;
		rzstd_decode(BIOSROM->data8, PsxCore::BiosSize, openbios_z, sizeof(openbios_z), &size);
	}
	biosId = 2166136261U;
	for(uint32 i = 0; i < PsxCore::BiosSize; i++) {
		biosId = (biosId ^ BIOSROM->data8[i]) * 16777619U;
	}

	//Every BIOS can start the discs of all regions
	strcpy(discRegion, GetRegionName(hasBios ? PsxCore::GetBiosInfo(*options.Bios).Region : region));

	const uint32 shellCall = FindShellCall();
	if(!program.empty()) {
		PIOMem = new MultiAccessSizeMem<65536, false>();
		memset(PIOMem->data8, 0, sizeof(PIOMem->data8));
		InstallProgram(program, shellCall);
	} else if(options.SkipIntro && shellCall) {
		BIOSROM->WriteU32(shellCall, 0);
	}

	for(uint32 segment : { 0x00000000U, 0x80000000U, 0xA0000000U }) {
		for(uint32 address = 0; address < 0x00800000; address += 0x200000) {
			CPU->SetFastMap(MainRAM.data8, segment + address, 0x200000);
		}
		CPU->SetFastMap(BIOSROM->data8, segment + 0x1FC00000, 0x80000);
		if(PIOMem) {
			CPU->SetFastMap(PIOMem->data8, segment + 0x1F000000, 0x10000);
		}
	}

	surface.pixels = pixels;
	surface.w = SurfaceWidth;
	surface.h = SurfaceHeight;
	surface.pitchinpix = SurfaceWidth;
	surface.format = MDFN_PixelFormat(MDFN_PixelFormat::ARGB32_8888);
	memset(pixels, 0, sizeof(pixels));
	memset(lineWidths, 0, sizeof(lineWidths));
	isFirstFrame = true;

	CDC->SetDisc(true, nullptr, nullptr);
	if(disc) {
		CDC->SetDisc(false, disc.get(), discRegion);
		discs.push_back(std::move(disc));
	}

	savedCardCount[0] = 0;
	savedCardCount[1] = 0;
	UpdateHooks();
	PSX_Reset(true);
	return true;
}

void PsxEngine::Unload()
{
	if(!CPU) {
		return;
	}

	ClearDebugger();
	cheats.clear();
	isMidFrame = false;
	isStepProcessed = false;
	frameClocks = 0;
	PsxDebug::isFrameAborted = false;

	TextMem.clear();
	delete CDC;
	delete SPU;
	delete CPU;
	delete FIO;
	delete BIOSROM;
	delete PIOMem;
	CDC = nullptr;
	SPU = nullptr;
	CPU = nullptr;
	FIO = nullptr;
	BIOSROM = nullptr;
	PIOMem = nullptr;
	GPU_Kill();
	DMA_Kill();
	discs.clear();
}

void PsxEngine::Reset()
{
	if(CPU) {
		PSX_Reset(false);
	}
}

void PsxEngine::SetDevice(int port, PsxDeviceType type, uint8_t* data)
{
	static constexpr const char* names[] = { "none", "gamepad", "dualshock", "mouse", "negcon", "guncon", "justifier" };
	if(FIO) {
		FIO->SetInput(port, names[(int)type], data);
	}
}

bool PsxEngine::SetDisc(const std::string& path)
{
	if(!CPU) {
		return false;
	}
	if(path.empty()) {
		CDC->SetDisc(true, nullptr, nullptr);
		return true;
	}

	PsxDisc* disc = nullptr;
	for(auto& opened : discs) {
		if(opened->GetPath() == path) {
			disc = opened.get();
		}
	}
	if(!disc) {
		std::unique_ptr<PsxDisc> newDisc = PsxDisc::Open(path);
		if(!newDisc) {
			return false;
		}
		disc = newDisc.get();
		discs.push_back(std::move(newDisc));
	}
	PsxDiscInfo info;
	CDC->SetDisc(false, disc, disc->Identify(info) ? discRegion : nullptr);
	return true;
}

//---- Memory cards ----

void PsxEngine::SetMemoryCardConnected(int slot, bool connected)
{
	if(FIO) {
		FIO->SetMemcard(slot, connected);
	}
}

void PsxEngine::SetMemoryCard(int slot, const uint8_t* data)
{
	if(FIO) {
		FIO->GetMemcard(slot)->WriteNV(data, 0, PsxCore::MemoryCardSize);
		savedCardCount[slot] = FIO->GetMemcardDirtyCount(slot);
	}
}

bool PsxEngine::WasMemoryCardWritten()
{
	bool written = false;
	for(int i = 0; i < 2 && FIO; i++) {
		const uint64 count = FIO->GetMemcardDirtyCount(i);
		written |= count != savedCardCount[i];
		savedCardCount[i] = count;
	}
	return written;
}

//---- Cheats ----

void PsxEngine::SetCheats(const std::vector<PsxCore::Cheat>& newCheats)
{
	cheats = newCheats;
}

//Codes of the GameShark (also called Action Replay, Pro Action Replay...). The device uses them at each frame.
static void ApplyCheats(uint32_t pressedButtons)
{
	auto read = [](uint32 address, unsigned size) {
		uint32 value = 0;
		for(unsigned i = 0; i < size; i++) {
			value |= (uint32)MainRAM.data8[(address + i) & 0x1FFFFF] << (i * 8);
		}
		return value;
	};
	auto write = [](uint32 address, uint32 value, unsigned size) {
		for(unsigned i = 0; i < size; i++) {
			PsxEngine::WriteMemory(PsxMemoryId::WorkRam, (address + i) & 0x1FFFFF, (uint8_t)(value >> (i * 8)));
		}
	};
	//In the codes, the first byte of the controller's data is the upper one
	const uint32 buttons = ((pressedButtons & 0xFF) << 8) | ((pressedButtons >> 8) & 0xFF);

	for(size_t i = 0; i < cheats.size(); i++) {
		const uint8_t type = cheats[i].Address >> 24;
		const uint32 address = cheats[i].Address & 0xFFFFFF;
		const uint32 value = cheats[i].Value;
		bool isTrue = true;
		switch(type) {
			case 0x80: write(address & ~1, value, 2); break;
			case 0x30: write(address, value, 1); break;
			case 0x10: write(address & ~1, read(address & ~1, 2) + value, 2); break;
			case 0x11: write(address & ~1, read(address & ~1, 2) - value, 2); break;
			case 0x20: write(address, read(address, 1) + value, 1); break;
			case 0x21: write(address, read(address, 1) - value, 1); break;

			case 0x1F:
				PsxEngine::WriteMemory(PsxMemoryId::Scratchpad, address & 0x3FE, (uint8_t)value);
				PsxEngine::WriteMemory(PsxMemoryId::Scratchpad, (address & 0x3FE) + 1, (uint8_t)(value >> 8));
				break;

			//The next code is only used when this is true
			case 0xD0: isTrue = read(address & ~1, 2) == value; break;
			case 0xD1: isTrue = read(address & ~1, 2) != value; break;
			case 0xD2: isTrue = read(address & ~1, 2) < value; break;
			case 0xD3: isTrue = read(address & ~1, 2) > value; break;
			case 0xD4: isTrue = buttons == value; break;
			case 0xE0: isTrue = read(address, 1) == (value & 0xFF); break;
			case 0xE1: isTrue = read(address, 1) != (value & 0xFF); break;
			case 0xE2: isTrue = read(address, 1) < (value & 0xFF); break;
			case 0xE3: isTrue = read(address, 1) > (value & 0xFF); break;

			//None of the next codes
			case 0xC0:
				if(read(address & ~1, 2) != value) {
					return;
				}
				break;

			case 0x50:
				//Repeats the next code: 5000nnbb dddd (n times, address + b, value + d)
				if(i + 1 < cheats.size()) {
					const uint8_t nextType = cheats[i + 1].Address >> 24;
					const unsigned size = nextType == 0x30 ? 1 : 2;
					if(nextType == 0x30 || nextType == 0x80) {
						for(uint32 j = 0; j < ((address >> 8) & 0xFF); j++) {
							write((cheats[i + 1].Address & 0xFFFFFF) + j * (address & 0xFF), cheats[i + 1].Value + j * value, size);
						}
					}
				}
				i++;
				break;

			case 0xC2:
				//Copies memory: C2ssssss nnnn, 80tttttt 0000
				if(i + 1 < cheats.size()) {
					for(uint32 j = 0; j < value; j++) {
						write((cheats[i + 1].Address & 0xFFFFFF) + j, read(address + j, 1), 1);
					}
				}
				i++;
				break;

			default: break;
		}

		if(!isTrue) {
			//Several conditions that follow each other must all be true. A code on 2 lines counts as one.
			auto getType = [&]() { return i < cheats.size() ? (uint8_t)(cheats[i].Address >> 24) : 0; };
			do {
				i++;
			} while((getType() >= 0xD0 && getType() <= 0xD4) || (getType() >= 0xE0 && getType() <= 0xE3));
			if(getType() == 0x50 || getType() == 0xC2) {
				i++;
			}
		}
	}
}

//---- Frames ----

PsxEngine::DisplayArea PsxEngine::GetDisplayArea()
{
	return { (int)GPU.HorizStart, (int)GPU.HorizEnd, (int)GPU.VertStart, (int)GPU.VertEnd, GPU.hmc_to_visible };
}

void PsxEngine::GetScreenPosition(uint32_t& line, uint32_t& clock)
{
	const uint32 firstLine = (GPU.DisplayMode & 0x08) ? 20 : 16;
	line = GPU.scanline >= firstLine ? GPU.scanline - firstLine : GPU.scanline + GPU.LinesPerField - firstLine;
	//The number of the line changes after the return of the beam, which is the last part of a line (200 clocks)
	const uint32 length = (GPU.DisplayMode & 0x08) ? 3405 : 3412;
	const uint32 remaining = GPU.LineClockCounter + (GPU.LinePhase ? 0 : 200);
	//The graphics chip only does its work when something needs it: add the time since the last one
	const int64_t elapsed = isRunning && stepTimestamp > GPU.lastts ? (int64_t)((GPU.GPUClockCounter + (uint64_t)(stepTimestamp - GPU.lastts) * GPU.GPUClockRatio) >> 16) : 0;
	clock = (uint32_t)std::min<int64_t>(length - 1, (remaining < length ? length - remaining : 0) + elapsed);
}

void PsxEngine::GetVideoMode(bool& isPalSignal, bool& isInterlaced)
{
	isPalSignal = CPU ? (GPU.DisplayMode & 0x08) != 0 : false;
	isInterlaced = CPU ? (GPU.DisplayMode & 0x20) != 0 : false;
}

bool PsxEngine::RunFrame(Frame& frame, uint32_t buttons)
{
	if(!isMidFrame) {
		instructionClock = -1;
		instructionIndex = 0;
		frameClocks = 0;
		isPictureStarted = false;
		ApplyCheats(buttons);
		FIO->UpdateInput();
	}
	isMidFrame = false;

	frameSpec.surface = &surface;
	frameSpec.LineWidths = lineWidths;
	frameSpec.VideoFormatChanged = isFirstFrame;
	frameSpec.InterlaceOn = (GPU.DisplayMode & 0x20) != 0;
	frameSpec.InterlaceField = frameSpec.InterlaceOn && GPU.field;
	isFirstFrame = false;
	GPU_StartFrame(&frameSpec);
	GPU.sl_zero_reached = isPictureStarted;
	SPU->StartFrame(PsxCore::AudioRate, 0);

	isRunning = true;
	stepTimestamp = 0;
	PsxDebug::isFrameAborted = false;
	Running = -1;
	const pscpu_timestamp_t timestamp = CPU->Run(0, false, false);
	isRunning = false;
	if(PsxDebug::isFrameAborted) {
		ResetInstructions();
		SPU->EndFrame(audioBuffer, false);
		return false;
	}

	RebaseClock(timestamp);
	ResetInstructions();
	FIO->UpdateOutput();
	frame.AudioCount = SPU->EndFrame(audioBuffer, false);
	frame.Audio = audioBuffer;
	frame.Clocks = frameClocks;
	frameClocks = 0;

	const bool isPalSignal = (GPU.DisplayMode & 0x08) != 0;
	frame.Interlaced = frameSpec.InterlaceOn;
	frame.Field = frameSpec.InterlaceField;
	frame.FirstLine = isPalSignal ? 20 : 16;
	frame.LineCount = (isPalSignal ? 288 : 240) << (frame.Interlaced ? 1 : 0);
	frame.Pixels = pixels + PictureOffset;
	frame.Pitch = SurfaceWidth;
	frame.LineWidths = lineWidths;
	return true;
}

//---- Save states ----

//Same as StateAction in Mednafen's psx.cpp
static void ProcessState(StateMem* sm, const unsigned load)
{
	SFORMAT variables[] = {
		SFPTR8(MainRAM.data8, 1024 * 2048),
		SFPTR32(SysControl.Regs, 9),
		SFVAR(PSX_PRNG.lcgo),
		SFVAR(PSX_PRNG.x),
		SFVAR(PSX_PRNG.y),
		SFVAR(PSX_PRNG.z),
		SFVAR(PSX_PRNG.c),
		SFEND
	};
	MDFNSS_StateAction(sm, load, false, variables, "MAIN");

	CPU->StateAction(sm, load, false);
	DMA_StateAction(sm, load, false);
	TIMER_StateAction(sm, load, false);
	SIO_StateAction(sm, load, false);
	CDC->StateAction(sm, load, false);
	MDEC_StateAction(sm, load, false);
	GPU_StateAction(sm, load, false);
	SPU->StateAction(sm, load, false);
	FIO->StateAction(sm, load, false);
	IRQ_StateAction(sm, load, false); //Must be the last one
	if(load) {
		ForceEventUpdates(0);
	}
}

uint32_t PsxEngine::GetBiosId()
{
	return biosId;
}

bool PsxEngine::SaveState(std::vector<uint8_t>& out, Position& position)
{
	position = {};
	if(!CPU || (isRunning && !isInStep)) {
		return false;
	}
	if(isRunning) {
		RebaseStep();
		isPictureStarted = GPU.sl_zero_reached;
	}
	if(isRunning || isMidFrame) {
		position.IsInFrame = 1;
		position.IsPictureStarted = isPictureStarted;
		position.FrameClocks = frameClocks;
		position.InstructionIndex = instructionIndex;
	}

	StateMem state;
	state.Out = &out;
	ProcessState(&state, 0);
	return true;
}

bool PsxEngine::LoadState(const uint8_t* data, uint32_t size, const Position& position)
{
	StateMem state;
	if(!CPU || (isRunning && !isInStep) || !state.Open(data, size)) {
		return false;
	}
	if(isRunning) {
		//The clocks of all the parts of the console must be 0
		RebaseStep();
		PsxDebug::isFrameAborted = true;
	}

	ProcessState(&state, StateVersion);
	isMidFrame = position.IsInFrame != 0;
	isPictureStarted = position.IsPictureStarted != 0;
	isStepProcessed = isMidFrame;
	frameClocks = position.FrameClocks;
	instructionClock = frameClocks;
	instructionIndex = position.InstructionIndex;
	//The state of the DualShock's sticks (see WriteDeviceData in PsxCore.cpp)
	FIO->UpdateOutput();
	return !state.HasError;
}
