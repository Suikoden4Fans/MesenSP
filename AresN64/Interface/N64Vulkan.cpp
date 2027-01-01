//The console's graphics chip (RDP) and the picture, drawn by the graphics card with paraLLEl-RDP. From ares' vulkan.cpp (see
//../src/LICENSE), with these changes:
//- the connection with the graphics card is kept when the game changes: it needs a lot of time
//- save states have what the chip keeps between two lists of commands: its settings, its texture memory and the bits of the RAM that
//  the processor can't see
//- without a graphics card that can be used, the console works, without the picture of this chip
#include <n64/n64.hpp>
#include "rdp_device.hpp"
#include "thread_id.hpp"
#include "N64Engine.h"

namespace ares::Nintendo64
{

	Vulkan vulkan;

	namespace
	{

		struct LoggingInterface : Util::LoggingInterface
		{
			auto log(const char* tag, const char* format, va_list args) -> bool
			{
				//Only errors: the others are about the time that the graphics card needs to prepare its programs
				if(strstr(tag, "ERROR")) {
					char buffer[1024];
					vsnprintf(buffer, sizeof(buffer), format, args);
					for(auto& c : buffer) {
						if(c == '\n') {
							c = 0;
						}
					}
					N64Engine::LogMessage(false, (string { "Graphics: ", buffer }).data());
				}
				return true;
			}
		} loggingInterface;

		//Never deleted: when the application is closed, the driver may already be gone
		struct GraphicsCard
		{
			::Vulkan::Context context;
			::Vulkan::Device device;
			bool isReady = false;

			GraphicsCard()
			{
				if(!::Vulkan::Context::init_loader(nullptr)) {
					return;
				}
				if(!context.init_instance_and_device(nullptr, 0, nullptr, 0, 0)) {
					return;
				}
				device.set_context(context);
				device.init_frame_contexts(3);
				isReady = true;
			}
		};

		auto graphicsCard() -> GraphicsCard&
		{
			static GraphicsCard* card = new GraphicsCard();
			return *card;
		}

		//Commands that only change the chip's settings: the last one of each type is a part of the save states
		enum : u32
		{
			FirstSetting = 0x2a,
			SettingCount = 0x40 - FirstSetting
		};

		auto isSetting(u32 code) -> bool
		{
			switch((::RDP::Op)code) {
				case ::RDP::Op::SetKeyGB:
				case ::RDP::Op::SetKeyR:
				case ::RDP::Op::SetConvert:
				case ::RDP::Op::SetScissor:
				case ::RDP::Op::SetPrimDepth:
				case ::RDP::Op::SetOtherModes:
				case ::RDP::Op::SetFillColor:
				case ::RDP::Op::SetFogColor:
				case ::RDP::Op::SetBlendColor:
				case ::RDP::Op::SetPrimColor:
				case ::RDP::Op::SetEnvColor:
				case ::RDP::Op::SetCombine:
				case ::RDP::Op::SetTextureImage:
				case ::RDP::Op::SetMaskImage:
				case ::RDP::Op::SetColorImage:
					return true;
			}
			return false;
		}

	}

	struct Vulkan::Implementation
	{
		Implementation(GraphicsCard& card, u8* data, u32 size);
		~Implementation();

		GraphicsCard& card;
		::RDP::CommandProcessor* processor = nullptr;
		atomic<const char*> crashError = nullptr;

		struct Validation : public ::RDP::ValidationInterface
		{
			Implementation& self;
			Validation(Implementation& i) : self(i) {}
			void report_rdp_crash(::RDP::ValidationError err, const char* message) override
			{
				self.crashError = message;
			}
		} validator { *this };

		//commands are u64 words, but the backend uses u32 swapped words.
		//size and offset are in u64 words.
		u32 buffer[0x10000] = {};
		u32 queueSize = 0;
		u32 queueOffset = 0;

		struct Settings
		{
			u32 commands[SettingCount][2] = {};
			u32 tiles[8][2] = {};
			u32 tileSizes[8][2] = {};
		} settings;

		::RDP::VIScanoutBuffer scanout;
	};

	//Without a graphics card: the bits of the RAM that only this chip uses
	static std::vector<u8> hiddenRam;

	auto Vulkan::supported() -> bool
	{
		return graphicsCard().isReady;
	}

	auto Vulkan::load(Node::Object) -> bool
	{
		if(implementation) {
			return true;
		}

		if(enable && supported()) {
			implementation = new Vulkan::Implementation(graphicsCard(), rdram.ram.data, rdram.ram.size);
			if(!implementation->processor) {
				delete implementation;
				implementation = nullptr;
			}
		}

		if(implementation) {
			rdram.hidden.data = (u8*)implementation->processor->begin_read_hidden_rdram();
		} else {
			enable = false;
			hiddenRam.assign(rdram.ram.size / 2, 3);
			rdram.hidden.data = hiddenRam.data();
		}
		return true;
	}

	auto Vulkan::unload() -> void
	{
		rdram.hidden.data = nullptr;
		if(implementation) {
			delete implementation;
		}
		implementation = nullptr;
	}

	auto Vulkan::restart() -> void
	{
		if(!implementation) {
			return;
		}
		serializer out;
		out(*this);
		unload();
		load();
		if(implementation) {
			serializer in { out.data(), out.size() };
			in(*this);
		}
	}

	auto Vulkan::render() -> bool
	{
		if(!implementation) {
			return false;
		}

		static constexpr u32 commandLength[64] = {
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			4,
			6,
			12,
			14,
			12,
			14,
			20,
			22,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			2,
			2,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
			1,
		};

		auto& command = rdp.command;

		u32 current = command.current & ~7;
		u32 end = command.end & ~7;
		u32 length = (end - current) / 8;
		if(current >= end) {
			return true;
		}

		u32* buffer = implementation->buffer;
		u32& queueSize = implementation->queueSize;
		u32& queueOffset = implementation->queueOffset;
		if(queueSize + length >= 0x8000) {
			return true;
		}

		if(!command.source) {
			do {
				buffer[queueSize * 2 + 0] = rdram.ram.read<Word>(current, RBusDevice::DP_DMA);
				current += 4;
				buffer[queueSize * 2 + 1] = rdram.ram.read<Word>(current, RBusDevice::DP_DMA);
				current += 4;
				queueSize++;
			} while(--length);
		} else {
			do {
				buffer[queueSize * 2 + 0] = rsp.dmem.read<Word>(current);
				current += 4;
				buffer[queueSize * 2 + 1] = rsp.dmem.read<Word>(current);
				current += 4;
				queueSize++;
			} while(--length);
		}

		while(queueOffset < queueSize) {
			u32* words = buffer + queueOffset * 2;
			u32 code = words[0] >> 24 & 63;
			u32 length = commandLength[code];

			if(queueOffset + length > queueSize) {
				//partial command, keep data around for next processing call
				command.start = command.current = command.end;
				return true;
			}

			if(code >= 8) {
				implementation->processor->enqueue_command(length * 2, words);
				if(isSetting(code)) {
					memcpy(implementation->settings.commands[code - FirstSetting], words, 8);
				} else if(::RDP::Op(code) == ::RDP::Op::SetTile) {
					memcpy(implementation->settings.tiles[words[1] >> 24 & 7], words, 8);
				}
			}

			if(::RDP::Op(code) == ::RDP::Op::SyncFull) {
				implementation->processor->wait_for_timeline(implementation->processor->signal_timeline());
				N64Engine::RestoreRam();
				rdp.syncFull();
			}

			queueOffset += length;
		}

		queueOffset = 0;
		queueSize = 0;
		command.current = command.end;
		return true;
	}

	auto Vulkan::frame() -> void
	{
		if(!implementation) {
			return;
		}
		implementation->processor->begin_frame_context();
	}

	auto Vulkan::writeWord(u32 address, u32 data) -> void
	{
		if(!implementation) {
			return;
		}
		implementation->processor->set_vi_register(::RDP::VIRegister(address), data);
	}

	auto Vulkan::scanoutAsync(bool field) -> bool
	{
		if(!implementation) {
			return false;
		}

		implementation->processor->set_vi_register(::RDP::VIRegister::VCurrentLine, field);

		//0 steps if scanning out at upscaled resolution.
		//each downscale step reduces output resolution to [width, height] * max(1, upscale >> downscale_steps)
		::RDP::ScanoutOptions options;
		options.downscale_steps = supersampleScanout ? 16 : 0;
		options.persist_frame_on_invalid_input = true; //this is a compatibility hack, but I'm not sure what for ...
		if(disableVideoInterfaceProcessing) {
			options.vi = { false, false, true, false, false, false };
		}
		options.blend_previous_frame = weaveDeinterlacing && !supersampleScanout;
		options.upscale_deinterlacing = !options.blend_previous_frame;

		if(implementation->scanout.fence) {
			implementation->scanout.fence->wait();
		}
		implementation->processor->scanout_async_buffer(implementation->scanout, options);
		return true;
	}

	auto Vulkan::mapScanoutRead(const u8*& rgba, u32& width, u32& height) -> void
	{
		if(!implementation || !implementation->scanout.fence || !implementation->scanout.width || !implementation->scanout.height) {
			rgba = nullptr;
			width = 0;
			height = 0;
		} else {
			implementation->scanout.fence->wait();
			rgba = (const u8*)implementation->card.device.map_host_buffer(*implementation->scanout.buffer, ::Vulkan::MEMORY_ACCESS_READ_BIT);
			width = implementation->scanout.width;
			height = implementation->scanout.height;
		}
	}

	auto Vulkan::unmapScanoutRead() -> void
	{
		if(implementation && implementation->scanout.buffer) {
			implementation->card.device.unmap_host_buffer(*implementation->scanout.buffer, ::Vulkan::MEMORY_ACCESS_READ_BIT);
		}
	}

	auto Vulkan::endScanout() -> void
	{
	}

	auto Vulkan::crashed() -> const char*
	{
		if(implementation) {
			return implementation->crashError;
		}
		return nullptr;
	}

	auto Vulkan::serialize(serializer& s) -> void
	{
		static constexpr u32 TmemSize = 4_KiB;

		//A state can come from a computer without a graphics card, and the other way around
		bool hasGraphics = (bool)implementation;
		s(hasGraphics);

		Implementation::Settings settings = implementation ? implementation->settings : Implementation::Settings {};
		std::vector<u32> queue;
		u32 queueSize = 0;
		if(implementation) {
			implementation->processor->idle();
			for(u32 n : range(8)) {
				implementation->processor->get_tile_size(n, settings.tileSizes[n]);
			}
			//The start of a command that isn't complete
			queueSize = implementation->queueSize - implementation->queueOffset;
			auto start = implementation->buffer + implementation->queueOffset * 2;
			queue.assign(start, start + queueSize * 2);
		}
		for(auto& command : settings.commands) {
			s(command);
		}
		for(auto& command : settings.tiles) {
			s(command);
		}
		for(auto& command : settings.tileSizes) {
			s(command);
		}
		s(queueSize);
		queueSize = min(queueSize, 64u);
		queue.resize(queueSize * 2);
		for(auto& word : queue) {
			s(word);
		}

		std::vector<u8> tmem(TmemSize);
		auto memory = implementation ? (u8*)implementation->processor->get_tmem() : nullptr;
		s(std::span<u8> { memory ? memory : tmem.data(), TmemSize });
		s(std::span<u8> { rdram.hidden.data, rdram.ram.size / 2 });

		if(s.reading() && implementation) {
			for(u32 n : range(SettingCount)) {
				auto command = settings.commands[n];
				if((command[0] >> 24 & 63) == FirstSetting + n && isSetting(FirstSetting + n)) {
					implementation->processor->enqueue_command(2, command);
				}
			}
			for(u32 n : range(8)) {
				if((settings.tiles[n][0] >> 24 & 63) == (u32)::RDP::Op::SetTile) {
					implementation->processor->enqueue_command(2, settings.tiles[n]);
				}
				implementation->processor->enqueue_command(2, settings.tileSizes[n]);
			}
			implementation->settings = settings;
			implementation->queueOffset = 0;
			implementation->queueSize = queueSize;
			memcpy(implementation->buffer, queue.data(), queueSize * 8);
			for(u32 address : range(14)) {
				if(address != (u32)::RDP::VIRegister::VCurrentLine) {
					writeWord(address, vi.readWord(address << 2, cpu));
				}
			}
			implementation->processor->idle();
		}
	}

	Vulkan::Implementation::Implementation(GraphicsCard& card, u8* data, u32 size) : card(card)
	{
		::RDP::CommandProcessorFlags flags = ::RDP::COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_HIDDEN_RDRAM_BIT | ::RDP::COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_TMEM_BIT;
		switch(vulkan.internalUpscale) {
			case 2: flags |= ::RDP::COMMAND_PROCESSOR_FLAG_UPSCALING_2X_BIT; break;
			case 4: flags |= ::RDP::COMMAND_PROCESSOR_FLAG_UPSCALING_4X_BIT; break;
			case 8: flags |= ::RDP::COMMAND_PROCESSOR_FLAG_UPSCALING_8X_BIT; break;
		}

		if(vulkan.internalUpscale > 1) {
			flags |= ::RDP::COMMAND_PROCESSOR_FLAG_SUPER_SAMPLED_DITHER_BIT;
			//rasky: this is explicitly disabled because we want to make sure we don't
			// read back the super sampled version, as it can cause artifacts. We want
			// parallelRDP to also produce a 1x render to use for readbacks.
			//flags |= ::RDP::COMMAND_PROCESSOR_FLAG_SUPER_SAMPLED_READ_BACK_BIT;
		}

		processor = new ::RDP::CommandProcessor(card.device, data, 0, size, size / 2, flags);
		if(!processor->device_is_supported()) {
			delete processor;
			processor = nullptr;
			return;
		}

		processor->set_validation_interface(&validator);
	}

	Vulkan::Implementation::~Implementation()
	{
		if(processor) {
			delete processor;
		}
	}

}

void N64Engine::SetThread()
{
	Util::register_thread_index(0);
	Util::set_thread_logging_interface(&ares::Nintendo64::loggingInterface);
}
