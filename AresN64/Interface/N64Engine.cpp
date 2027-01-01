//What N64Core needs from ares' code: start, frames, controllers, memories, cheats, states
#include <n64/n64.hpp>
#include "N64Engine.h"
#include "N64Debug.h"
#include <nall/gdb/server.hpp>

namespace
{
	N64Engine::Host host = {};
}

void N64Engine::SetHost(const Host& newHost)
{
	host = newHost;
}

void N64Engine::LogMessage(bool isError, const char* message)
{
	if(host.Log) {
		host.Log(host.Context, isError, message);
	}
}

namespace ares
{
	//Messages of the engine about unusual things that a game does: each one is only shown once
	auto Debug::log(const string& text) -> void
	{
		if(_messages.size() < 64 && std::ranges::find(_messages, text) == _messages.end()) {
			_messages.push_back(text);
			N64Engine::LogMessage(false, text.data());
		}
	}

	auto Debug::reset() -> void
	{
		_messages.clear();
	}
}

namespace ares::Nintendo64
{
	//ares' controller, with the buttons of this project instead of ares' own settings for the stick
	struct Pad : Gamepad
	{
		n32 state = 0;
		bool rumbled = false; //In this frame

		Pad(Node::Port parent) : Gamepad(parent) {}
		auto read() -> n32 override { return state; }

		//What ares' states don't have
		auto serializeMore(serializer& s) -> void
		{
			s(bank);
			s(pakDetectLatched);
		}
	};

	struct PadMouse : Mouse
	{
		n32 state = 0;

		PadMouse(Node::Port parent) : Mouse(parent) {}
		auto read() -> n32 override { return state; }
	};

	struct EnginePlatform : ares::Platform
	{
		VFS::Pak cartridgePak;

		auto pak(Node::Object node) -> VFS::Pak override
		{
			if(node->cast<Node::System>()) {
				return std::make_shared<vfs::directory>();
			}
			if(node->name() == "Gamepad") {
				auto pak = std::make_shared<vfs::directory>();
				pak->append("save.pak", 32_KiB);
				return pak;
			}
			return cartridgePak;
		}

		auto input(Node::Input::Input node) -> void override;
	};

	static EnginePlatform enginePlatform;
	static Node::System root;
	static ControllerPort* const ports[] = { &controllerPort1, &controllerPort2, &controllerPort3, &controllerPort4 };
	static N64DeviceType deviceTypes[N64Input::DeviceCount] = {};
	static N64PakType pakTypes[N64Input::DeviceCount] = {};
	static N64VideoSettings videoSettings = {};
	static std::vector<N64Core::Cheat> cheats;

	static auto getPad(int port) -> Pad*
	{
		return deviceTypes[port] == N64DeviceType::Controller ? (Pad*)ports[port]->device.get() : nullptr;
	}

	auto EnginePlatform::input(Node::Input::Input node) -> void
	{
		auto rumble = node->cast<Node::Input::Rumble>();
		if(rumble && rumble->enable()) {
			for(int i = 0; i < N64Input::DeviceCount; i++) {
				if(auto pad = getPad(i)) {
					pad->rumbled |= pad->motor == rumble;
				}
			}
		}
	}

	//What the console's own boot program does before it starts the one of the cartridge (the PIF's ROM, which belongs to Nintendo,
	//isn't a part of this project): see https://n64brew.dev/wiki/Initial_Program_Load
	static auto boot(bool isReset) -> void
	{
		//The PIF and the security chip check each other: the processor's part of this talk
		auto sendToPif = [](u8 command) {
			pif.ramWriteCommand(pif.ramReadCommand() | command);
			pif.mainHLE();
		};
		pif.mainHLE();
		n8 osInfo = pif.ram.read<Byte>(0x25);
		n8 seed = pif.ram.read<Byte>(0x26);
		sendToPif(0x10);
		for(u32 i : range(6)) {
			pif.ram.write<Byte>(0x32 + i, cic.checksum >> (40 - i * 8));
		}
		sendToPif(0x20);
		sendToPif(0x40);
		pif.Thread::clock = 0;

		rsp.status.halted = 1;
		vi.io.coincidence = 0x3ff;
		mi.lower(MI::IRQ::SP);
		mi.lower(MI::IRQ::PI);
		mi.lower(MI::IRQ::VI);
		mi.raise(MI::IRQ::AI);

		//The first word of the cartridge says how fast it can be read
		u32 speed = cartridge.rom.read<Word>(0);
		pi.bsd1.latency = speed;
		pi.bsd1.pulseWidth = speed >> 8;
		pi.bsd1.pageSize = speed >> 16;
		pi.bsd1.releaseDuration = speed >> 20;
		pi.io.pbusAddress = 0x1000'1000;

		//The program of the cartridge runs from the RSP's memory
		for(u32 address = 0x40; address < 0x1000; address += 4) {
			rsp.dmem.write<Word>(address, cartridge.rom.read<Word>(address));
		}
		//Some of these programs (security chips 6105 and 7105) also use this, a part of the boot program that is still there
		static constexpr u32 rest[] = { 0x3c0dbfc0, 0x8da807fc, 0x25ad07c0, 0x31080080, 0x5500fffc, 0x3c0dbfc0, 0x8da80024, 0x3c0bb000 };
		for(u32 i : range(8)) {
			rsp.imem.write<Word>(i * 4, rest[i]);
		}

		cpu.setControlRegister(12, 0x3400'0000);
		cpu.setControlRegister(13, 0);
		cpu.setControlRegister(16, 0x0006'e463);

		auto& r = cpu.ipu.r;
		r[11].u64 = 0xffff'ffff'a400'0040; //T3
		r[19].u64 = osInfo.bit(3); //S3: disk drive
		r[20].u64 = Region::PAL() ? 0 : 1; //S4: PAL, NTSC
		r[21].u64 = isReset; //S5
		r[22].u64 = seed; //S6
		r[23].u64 = osInfo.bit(2) | (Region::PAL() ? 6 : 0); //S7: version
		r[29].u64 = 0xffff'ffff'a400'1ff0; //SP
		r[31].u64 = Region::PAL() ? 0xffff'ffff'a400'1554 : 0xffff'ffff'a400'1550; //RA
		cpu.pipeline.setPc(0xffff'ffff'a400'0040);
	}
}

using namespace ares;
using namespace ares::Nintendo64;

bool N64Engine::HasGraphics()
{
	return vulkan.implementation != nullptr;
}

//The cartridge's memory is the one of N64Core, without a copy (up to 64 MB). When a game starts again, it keeps the changes that were
//made in the memory viewer: Emulator::InitConsole copies them from the memory of the previous N64Core.
static void AttachRom(std::vector<uint8_t>& rom)
{
	auto& memory = cartridge.rom;
	memory.reset();
	memory.data = rom.data();
	memory.size = (u32)rom.size();
	const u32 mask = bit::round(memory.size) - 1;
	memory.maskByte = mask;
	memory.maskHalf = mask & ~1;
	memory.maskWord = mask & ~3;
	memory.maskDual = mask & ~7;
	if(memory.size > 0x03ff'0000) {
		//The messages of homebrew programs use the end of this part of the memory map
		pi.detach(cartridge.isviewer);
	}
}

bool N64Engine::Load(const Options& options)
{
	Unload();
	ares::platform = &enginePlatform;
	_debug.reset();

	Nintendo64::option("Recompiler", "true");
	Nintendo64::option("Deterministic Entropy", "true");
	Nintendo64::option("Expansion Pak", options.ExpansionPak ? "true" : "false");
	vulkan.enable = true;

	auto pak = std::make_shared<vfs::directory>();
	pak->setAttribute("title", options.Info->Title.c_str());
	pak->setAttribute("region", options.IsPal ? "PAL" : "NTSC");
	pak->setAttribute("cic", options.Info->SecurityChip.c_str());
	auto addSave = [&](const char* name, u32 size) {
		std::vector<u8> empty(size, 0xff);
		pak->append(name, empty);
	};
	switch(options.SaveType) {
		case N64SaveType::Eeprom4K: addSave("save.eeprom", 512); break;
		case N64SaveType::Eeprom16K: addSave("save.eeprom", 2_KiB); break;
		case N64SaveType::Sram: addSave("save.ram", 32_KiB); break;
		case N64SaveType::Sram96K: addSave("save.ram", 96_KiB); break;
		case N64SaveType::Sram128K: addSave("save.ram", 128_KiB); break;
		case N64SaveType::FlashRam:
			addSave("save.flash", 128_KiB);
			pak->setAttribute("flash/model", options.Info->FlashModel.empty() ? "Unknown" : options.Info->FlashModel.c_str());
			break;
		default: break;
	}
	if(options.Info->HasClock) {
		addSave("save.rtc", 32);
	}
	enginePlatform.cartridgePak = pak;

	if(!Nintendo64::load(root, options.IsPal ? "[Nintendo] Nintendo 64 (PAL)" : "[Nintendo] Nintendo 64 (NTSC)")) {
		Unload();
		return false;
	}
	cartridgeSlot.port->allocate();
	cartridgeSlot.port->connect();
	AttachRom(*options.Rom);

	root->power(false);
	vulkan.load();
	boot(false);
	return true;
}

void N64Engine::Unload()
{
	if(root) {
		for(int i = 0; i < N64Input::DeviceCount; i++) {
			SetDevice(i, N64DeviceType::None, N64PakType::None);
		}
		cartridge.rom.data = nullptr; //See AttachRom
		root->unload();
		root.reset();
		ClearFrozen();
	}
	enginePlatform.cartridgePak.reset();
}

void N64Engine::Reset()
{
	root->power(true);
	vulkan.load();
	boot(true);
}

//---- Controllers ----

void N64Engine::SetDevice(int index, N64DeviceType type, N64PakType pak)
{
	ControllerPort& port = *ports[index];
	if(deviceTypes[index] != type) {
		port.port->disconnect();
		port.device.reset();
		deviceTypes[index] = type;
		pakTypes[index] = N64PakType::None;
		switch(type) {
			case N64DeviceType::Controller: port.device = std::make_unique<Pad>(port.port); break;
			case N64DeviceType::Mouse: port.device = std::make_unique<PadMouse>(port.port); break;
			default: break;
		}
	}

	Pad* pad = getPad(index);
	if(pad && pakTypes[index] != pak) {
		pakTypes[index] = pak;
		pad->port->disconnect();
		if(pak != N64PakType::None) {
			pad->port->allocate(pak == N64PakType::ControllerPak ? "Controller Pak" : "Rumble Pak");
			pad->port->connect();
		}
	}
}

void N64Engine::SetInput(int index, const N64DeviceInput& input)
{
	n32 state = (input.Buttons << 16) | ((u8)input.X << 8) | (u8)input.Y;
	if(deviceTypes[index] == N64DeviceType::Mouse) {
		((PadMouse*)ports[index]->device.get())->state = state;
	} else if(Pad* pad = getPad(index)) {
		static constexpr u32 reset = (N64Buttons::L | N64Buttons::R | N64Buttons::Start) << 16;
		if((state & reset) == reset) {
			//The controller's center for the stick: this is how the console's controllers work
			state = (state & ~((N64Buttons::Start << 16) | 0xffff)) | 1 << 23;
		}
		pad->state = state;
	}
}

//---- Frames ----

static void ProcessCheats();

void N64Engine::SetVideoSettings(const N64VideoSettings& settings)
{
	bool needRestart = settings.Scale != vulkan.internalUpscale;
	vulkan.internalUpscale = settings.Scale;
	vulkan.supersampleScanout = settings.Supersampling && settings.Scale > 1;
	vulkan.outputUpscale = vulkan.supersampleScanout ? 1 : vulkan.internalUpscale;
	vulkan.disableVideoInterfaceProcessing = !settings.VideoInterfaceFilters;
	vulkan.weaveDeinterlacing = settings.WeaveDeinterlacing;
	if(root) {
		if(needRestart) {
			vulkan.restart();
		}
		vi.screen->resize(640 * vulkan.outputUpscale, 576 * vulkan.outputUpscale);
	}
}

void N64Engine::RunFrame(N64Frame& frame)
{
	for(int i = 0; i < N64Input::DeviceCount; i++) {
		if(Pad* pad = getPad(i)) {
			pad->rumbled = false;
		}
	}
	ai.stream->blocks().clear();
	RestoreRam();
	ProcessCheats();

	root->run();

	if(vi.screen->update()) {
		frame.Pixels = vi.screen->pixels().data();
		frame.Width = vi.screen->viewportWidth();
		frame.Height = vi.screen->viewportHeight();
		frame.Pitch = 640 * vulkan.outputUpscale;
	}

	frame.Audio.clear();
	for(auto& block : ai.stream->blocks()) {
		frame.Audio.push_back({ block.samples.data(), (uint32_t)block.samples.size() / 2, (uint32_t)(block.frequency + 0.5) });
	}

	for(int i = 0; i < N64Input::DeviceCount; i++) {
		Pad* pad = getPad(i);
		frame.Rumble[i] = pad && (pad->rumbled || (pad->motor && pad->motor->enable()));
	}
}

double N64Engine::GetFps()
{
	if(!vi.active() || vi.io.quarterLineDuration < 1000 || vi.io.halfLinesPerField < 200) {
		return Region::PAL() ? 50.0 : 60.0;
	}
	double lines = vi.io.halfLinesPerField.bit(0) ? (vi.io.halfLinesPerField + 1) / 2 : (vi.io.halfLinesPerField + 1) / 2.0;
	return (double)Nintendo64::system.videoFrequency() / ((vi.io.quarterLineDuration + 1) * lines);
}

void N64Engine::GetScreenPosition(uint32_t& line, uint32_t& clock)
{
	//The clock of the video interface is the time until the next line
	s64 duration = (s64)(vi.io.quarterLineDuration + 1) * Nintendo64::system.frequency() / Nintendo64::system.videoFrequency();
	s64 remaining = vi.Thread::clock - cpu.Thread::clock;
	line = vi.io.vcounter;
	clock = (uint32_t)std::clamp<s64>(duration - remaining, 0, std::max<s64>(0, duration - 1));
}

//---- Memories ----

uint8_t* N64Engine::GetMemory(N64MemoryId id, uint32_t& size)
{
	auto get = [&](auto& memory) {
		size = memory.size;
		return memory.data;
	};

	size = 0;
	if(!root) {
		return nullptr;
	}
	switch(id) {
		case N64MemoryId::WorkRam: return get(rdram.ram);
		case N64MemoryId::RspDmem: return get(rsp.dmem);
		case N64MemoryId::RspImem: return get(rsp.imem);
		case N64MemoryId::PrgRom: return get(cartridge.rom);
		case N64MemoryId::SaveRam:
			if(cartridge.eeprom) {
				return get(cartridge.eeprom);
			} else if(cartridge.flash) {
				return get(cartridge.flash);
			}
			return get(cartridge.ram);
		case N64MemoryId::ControllerPak1:
		case N64MemoryId::ControllerPak2:
		case N64MemoryId::ControllerPak3:
		case N64MemoryId::ControllerPak4: {
			Pad* pad = getPad((int)id - (int)N64MemoryId::ControllerPak1);
			return pad ? get(pad->ram) : nullptr;
		}
		case N64MemoryId::PifRam: return get(pif.ram);
		default: return nullptr;
	}
}

//The lines of the processor's data cache that can have this address: 2, because the virtual address can have another bit 12
template<typename F>
static void forEachCacheLine(u32 address, F callback)
{
	for(u32 bit : { 0x0000u, 0x1000u }) {
		auto& line = cpu.dcache.line((address & 0xfff) | bit);
		if(line.hit(address)) {
			callback(line);
		}
	}
}

void N64Engine::ReadMemory(N64MemoryId id, uint32_t offset, uint32_t count, uint8_t* out)
{
	uint32_t size;
	const uint8_t* memory = GetMemory(id, size);
	if(!memory || offset >= size) {
		memset(out, 0, count);
		return;
	}
	const uint32_t available = std::min(count, size - offset);
	memset(out + available, 0, count - available);

	const uint32_t order = GetByteOrder(id);
	if(order == 0) {
		memcpy(out, memory + offset, available);
		return;
	}

	uint32_t i = 0;
	if((offset & 3) == 0) {
		for(; i + 4 <= available; i += 4) {
			uint32_t value;
			memcpy(&value, memory + offset + i, 4);
			value = bswap32(value);
			memcpy(out + i, &value, 4);
		}
	}
	for(; i < available; i++) {
		out[i] = memory[(offset + i) ^ order];
	}

	if(id == N64MemoryId::WorkRam) {
		//The processor's cache has what wasn't written to the RAM yet
		if(available <= 16) {
			for(i = 0; i < available; i++) {
				forEachCacheLine(offset + i, [&](auto& line) { out[i] = line.bytes[((offset + i) & 15) ^ 3]; });
			}
			return;
		}
		for(auto& line : cpu.dcache.lines) {
			if(line.valid() && line.dirty) {
				const u32 address = (line.tagKey & ~0xfffu) | (line.index & 0xfff);
				if(address + 16 > offset && address < offset + available) {
					for(u32 n = 0; n < 16; n++) {
						if(address + n >= offset && address + n < offset + available) {
							out[address + n - offset] = line.bytes[n ^ 3];
						}
					}
				}
			}
		}
	}
}

void N64Engine::WriteMemory(N64MemoryId id, uint32_t offset, uint8_t value)
{
	uint32_t size;
	uint8_t* memory = GetMemory(id, size);
	if(!memory || offset >= size) {
		return;
	}
	memory[offset ^ GetByteOrder(id)] = value;
	UpdateFrozen(id, offset, value);

	if(id == N64MemoryId::WorkRam) {
		forEachCacheLine(offset, [&](auto& line) { line.bytes[(offset & 15) ^ 3] = value; });
		//The value can be a part of an instruction
		for(u32 bit : { 0x0000u, 0x1000u }) {
			auto& line = cpu.icache.line((offset & 0xfff) | bit);
			if(line.hit(offset)) {
				((u8*)line.words)[(offset & 31) ^ 3] = value;
			}
		}
		cpu.recompiler.invalidateRange(offset, 1);
	} else if(id == N64MemoryId::RspImem) {
		rsp.recompiler.invalidate(offset & ~7u, 8);
	}
}

std::vector<uint8_t> N64Engine::GetClockData()
{
	std::vector<uint8_t> data;
	if(root && cartridge.rtc.present) {
		//The time when it was saved: the clock continues when the game is closed
		cartridge.rtc.ram.write<Dual>(24, time(0));
		for(u32 i = 0; i < 32; i++) {
			data.push_back(cartridge.rtc.ram.read<Byte>(i));
		}
	}
	return data;
}

void N64Engine::SetClockData(const std::vector<uint8_t>& data)
{
	if(root && cartridge.rtc.present && data.size() == 32) {
		for(u32 i = 0; i < 32; i++) {
			cartridge.rtc.ram.write<Byte>(i, data[i]);
		}
		s64 elapsed = (s64)time(0) - (s64)cartridge.rtc.ram.read<Dual>(24);
		if(elapsed > 0) {
			cartridge.rtc.advance((int)std::min<s64>(elapsed, INT_MAX));
		}
	}
}

//---- Cheats ----

void N64Engine::SetCheats(const std::vector<N64Core::Cheat>& newCheats)
{
	cheats = newCheats;
}

//The codes of the GameShark
static void ProcessCheats()
{
	auto read = [](u32 address, u32 size) {
		uint8_t data[2] = {};
		N64Engine::ReadMemory(N64MemoryId::WorkRam, address, size, data);
		return size == 2 ? data[0] << 8 | data[1] : data[0];
	};
	auto write = [](u32 address, u32 size, u32 value) {
		if(size == 2) {
			N64Engine::WriteMemory(N64MemoryId::WorkRam, address, value >> 8);
			address++;
		}
		N64Engine::WriteMemory(N64MemoryId::WorkRam, address, value);
	};

	u32 repeatCount = 0;
	u32 addressStep = 0;
	u16 valueStep = 0;
	bool skip = false;
	for(const N64Core::Cheat& cheat : cheats) {
		const u32 type = cheat.Address >> 24;
		const u32 size = (type & 1) ? 2 : 1;
		const u32 address = cheat.Address & 0x00ffffff & ~(size - 1);
		const u32 value = size == 2 ? cheat.Value : cheat.Value & 0xff;
		switch(type) {
			case 0x80:
			case 0x81: //Write 8 or 16 bits
			case 0xa0:
			case 0xa1:
				if(!skip) {
					for(u32 i = 0; i < std::max(1u, repeatCount); i++) {
						write(address + i * addressStep, size, value + i * valueStep);
					}
				}
				skip = false;
				repeatCount = 0;
				break;

			case 0xd0:
			case 0xd1: //The next code is only used when the value is the same...
			case 0xd2:
			case 0xd3: { //...or when it's another one
				const bool isSame = read(address, size) == value;
				skip |= isSame != (type < 0xd2);
				break;
			}

			case 0x50: //The next code is used several times
				repeatCount = (cheat.Address >> 8) & 0xff;
				addressStep = cheat.Address & 0xff;
				valueStep = cheat.Value;
				break;

			default:
				//The others are for the GameShark itself: its button, the start of the game...
				skip = false;
				repeatCount = 0;
				break;
		}
	}
}

//---- States ----

namespace ares::Nintendo64
{
	//What ares' own states don't have
	static auto serializeMore(serializer& s) -> void
	{
		for(int i = 0; i < N64Input::DeviceCount; i++) {
			if(auto pad = getPad(i)) {
				pad->serializeMore(s);
			}
		}
		s(cpu.totalClocks);
		s(vulkan);
	}

	//These aren't in the states of version 2.2.1.8's first build: they come last
	static auto serializeInstruction(serializer& s) -> void
	{
		bool isShown = N64Engine::IsInstructionShown();
		s(cpu.jitClockTarget);
		s(isShown);
		if(s.reading()) {
			N64Engine::SetStateLoaded(isShown);
		}
	}

	//These came after it
	static auto serializeBlock(serializer& s) -> void
	{
		bool isActive = false;
		bool isConditional = false;
		u32 endAddress = 0;
		N64Engine::GetCurrentBlock(isActive, isConditional, endAddress);
		s(isActive);
		s(isConditional);
		s(endAddress);
		if(s.reading()) {
			N64Engine::SetCurrentBlock(isActive, isConditional, endAddress);
		}
	}

	//And this came after the block
	static auto serializeGraphics(serializer& s) -> void
	{
		s(rdp.isLastCommand);
	}
}

void N64Engine::SaveState(std::vector<uint8_t>& out)
{
	serializer s = Nintendo64::system.serialize(false);
	serializeMore(s);
	serializeInstruction(s);
	serializeBlock(s);
	serializeGraphics(s);
	out.insert(out.end(), s.data(), s.data() + s.size());
}

bool N64Engine::LoadState(const uint8_t* data, uint32_t size)
{
	serializer s { data, size };
	if(!Nintendo64::system.unserialize(s)) {
		return false;
	}
	serializeMore(s);
	if(s.size() < size) {
		serializeInstruction(s);
	} else {
		cpu.jitClockTarget = 0;
		SetStateLoaded(false);
	}
	if(s.size() < size) {
		serializeBlock(s);
	} else {
		SetCurrentBlock(false, false, 0);
	}
	rdp.isLastCommand = false;
	if(s.size() < size) {
		serializeGraphics(s);
	}
	vi.refreshed = false;
	RefreshFrozen();
	return s.size() == size;
}
