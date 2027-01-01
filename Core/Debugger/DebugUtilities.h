#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Shared/MemoryType.h"
#include "Utilities/HexUtilities.h"

class DebugUtilities
{
public:
	static constexpr MemoryType GetCpuMemoryType(CpuType type)
	{
		switch(type) {
			case CpuType::Snes: return MemoryType::SnesMemory;
			case CpuType::Spc: return MemoryType::SpcMemory;
			case CpuType::NecDsp: return MemoryType::NecDspMemory;
			case CpuType::Sa1: return MemoryType::Sa1Memory;
			case CpuType::Gsu: return MemoryType::GsuMemory;
			case CpuType::Cx4: return MemoryType::Cx4Memory;
			case CpuType::St018: return MemoryType::St018Memory;
			case CpuType::Gameboy: return MemoryType::GameboyMemory;
			case CpuType::Nes: return MemoryType::NesMemory;
			case CpuType::Pce: return MemoryType::PceMemory;
			case CpuType::Sms: return MemoryType::SmsMemory;
			case CpuType::Gba: return MemoryType::GbaMemory;
			case CpuType::Ws: return MemoryType::WsMemory;
			case CpuType::MdM68k: return MemoryType::MdMemory;
			case CpuType::MdZ80: return MemoryType::MdZ80Memory;
			case CpuType::McdM68k: return MemoryType::McdMemory;
			case CpuType::M32xMaster: return MemoryType::M32xMasterMemory;
			case CpuType::M32xSlave: return MemoryType::M32xSlaveMemory;
			case CpuType::Atari: return MemoryType::AtariMemory;
			case CpuType::Lynx: return MemoryType::LynxMemory;
			case CpuType::NdsArm9: return MemoryType::NdsArm9Memory;
			case CpuType::NdsArm7: return MemoryType::NdsArm7Memory;
			case CpuType::SaturnMaster: return MemoryType::SaturnMasterMemory;
			case CpuType::SaturnSlave: return MemoryType::SaturnSlaveMemory;
			case CpuType::SaturnM68k: return MemoryType::SaturnM68kMemory;
			case CpuType::DreamcastSh4: return MemoryType::DreamcastSh4Memory;
			case CpuType::DreamcastArm7: return MemoryType::DreamcastArm7Memory;
			case CpuType::Psx: return MemoryType::PsxMemory;
			case CpuType::N64: return MemoryType::N64Memory;
			case CpuType::N64Rsp: return MemoryType::N64RspMemory;
			case CpuType::ArcadeM68k: return MemoryType::ArcadeMemory;
			case CpuType::ArcadeZ80: return MemoryType::ArcadeZ80Memory;
		}

		throw std::runtime_error("Invalid CPU type");
	}

	static constexpr int GetProgramCounterSize(CpuType type)
	{
		switch(type) {
			case CpuType::Snes: return 6;
			case CpuType::Spc: return 4;
			case CpuType::NecDsp: return 6;
			case CpuType::Sa1: return 6;
			case CpuType::Gsu: return 6;
			case CpuType::Cx4: return 6;
			case CpuType::St018: return 8;
			case CpuType::Gameboy: return 4;
			case CpuType::Nes: return 4;
			case CpuType::Pce: return 4;
			case CpuType::Sms: return 4;
			case CpuType::Gba: return 8;
			case CpuType::Ws: return 5;
			case CpuType::MdM68k: return 6;
			case CpuType::MdZ80: return 4;
			case CpuType::McdM68k: return 6;
			case CpuType::M32xMaster: return 8;
			case CpuType::M32xSlave: return 8;
			case CpuType::Atari: return 4;
			case CpuType::Lynx: return 4;
			case CpuType::NdsArm9: return 8;
			case CpuType::NdsArm7: return 8;
			case CpuType::SaturnMaster: return 8;
			case CpuType::SaturnSlave: return 8;
			case CpuType::SaturnM68k: return 6;
			case CpuType::DreamcastSh4: return 8;
			case CpuType::DreamcastArm7: return 6;
			case CpuType::Psx: return 8;
			case CpuType::N64: return 8;
			case CpuType::N64Rsp: return 4;
			case CpuType::ArcadeM68k: return 6;
			case CpuType::ArcadeZ80: return 4;
		}

		throw std::runtime_error("Invalid CPU type");
	}

	static constexpr ByteCodeFormat GetByteCodeFormat(CpuType type)
	{
		switch(type) {
			case CpuType::St018:
			case CpuType::Gba:
			case CpuType::NdsArm9:
			case CpuType::NdsArm7:
			case CpuType::DreamcastSh4:
			case CpuType::DreamcastArm7:
			case CpuType::Psx:
				return ByteCodeFormat::HexValue;

			case CpuType::N64:
			case CpuType::N64Rsp:
				return ByteCodeFormat::BigEndianHexValue;
		}

		return ByteCodeFormat::Bytes;
	}

	static constexpr CpuType ToCpuType(MemoryType type)
	{
		switch(type) {
			case MemoryType::SnesMemory:
			case MemoryType::SnesCgRam:
			case MemoryType::SnesPrgRom:
			case MemoryType::SnesSaveRam:
			case MemoryType::SnesSpriteRam:
			case MemoryType::SnesVideoRam:
			case MemoryType::SnesWorkRam:
			case MemoryType::BsxMemoryPack:
			case MemoryType::BsxPsRam:
			case MemoryType::SufamiTurboFirmware:
			case MemoryType::SufamiTurboSecondCart:
			case MemoryType::SufamiTurboSecondCartRam:
			case MemoryType::SnesRegister:
				return CpuType::Snes;

			case MemoryType::SpcMemory:
			case MemoryType::SpcRam:
			case MemoryType::SpcRom:
			case MemoryType::SpcDspRegisters:
				return CpuType::Spc;

			case MemoryType::GsuMemory:
			case MemoryType::GsuWorkRam:
				return CpuType::Gsu;

			case MemoryType::Sa1InternalRam:
			case MemoryType::Sa1Memory:
				return CpuType::Sa1;

			case MemoryType::NecDspMemory:
			case MemoryType::DspDataRam:
			case MemoryType::DspDataRom:
			case MemoryType::DspProgramRom:
				return CpuType::NecDsp;

			case MemoryType::Cx4DataRam:
			case MemoryType::Cx4Memory:
				return CpuType::Cx4;

			case MemoryType::St018Memory:
			case MemoryType::St018PrgRom:
			case MemoryType::St018DataRom:
			case MemoryType::St018WorkRam:
				return CpuType::St018;

			case MemoryType::GbPrgRom:
			case MemoryType::GbWorkRam:
			case MemoryType::GbCartRam:
			case MemoryType::GbHighRam:
			case MemoryType::GbBootRom:
			case MemoryType::GbVideoRam:
			case MemoryType::GbSpriteRam:
			case MemoryType::GbBgPaletteRam:
			case MemoryType::GbObjPaletteRam:
			case MemoryType::GameboyMemory:
				return CpuType::Gameboy;

			case MemoryType::NesChrRam:
			case MemoryType::NesChrRom:
			case MemoryType::NesInternalRam:
			case MemoryType::NesMemory:
			case MemoryType::NesNametableRam:
			case MemoryType::NesMapperRam:
			case MemoryType::NesPaletteRam:
			case MemoryType::NesPpuMemory:
			case MemoryType::NesPrgRom:
			case MemoryType::NesSaveRam:
			case MemoryType::NesSpriteRam:
			case MemoryType::NesSecondarySpriteRam:
			case MemoryType::NesWorkRam:
				return CpuType::Nes;

			case MemoryType::PceMemory:
			case MemoryType::PcePrgRom:
			case MemoryType::PceWorkRam:
			case MemoryType::PceSaveRam:
			case MemoryType::PceCdromRam:
			case MemoryType::PceCardRam:
			case MemoryType::PceAdpcmRam:
			case MemoryType::PceArcadeCardRam:
			case MemoryType::PceVideoRam:
			case MemoryType::PceVideoRamVdc2:
			case MemoryType::PcePaletteRam:
			case MemoryType::PceSpriteRam:
			case MemoryType::PceSpriteRamVdc2:
				return CpuType::Pce;

			case MemoryType::SmsMemory:
			case MemoryType::SmsPrgRom:
			case MemoryType::SmsWorkRam:
			case MemoryType::SmsCartRam:
			case MemoryType::SmsBootRom:
			case MemoryType::SmsVideoRam:
			case MemoryType::SmsPaletteRam:
			case MemoryType::SmsPort:
				return CpuType::Sms;

			case MemoryType::GbaMemory:
			case MemoryType::GbaPrgRom:
			case MemoryType::GbaBootRom:
			case MemoryType::GbaSaveRam:
			case MemoryType::GbaIntWorkRam:
			case MemoryType::GbaExtWorkRam:
			case MemoryType::GbaVideoRam:
			case MemoryType::GbaSpriteRam:
			case MemoryType::GbaPaletteRam:
				return CpuType::Gba;

			case MemoryType::WsMemory:
			case MemoryType::WsPrgRom:
			case MemoryType::WsWorkRam:
			case MemoryType::WsCartRam:
			case MemoryType::WsCartEeprom:
			case MemoryType::WsBootRom:
			case MemoryType::WsInternalEeprom:
			case MemoryType::WsPort:
				return CpuType::Ws;

			case MemoryType::MdMemory:
			case MemoryType::MdPrgRom:
			case MemoryType::MdWorkRam:
			case MemoryType::MdSaveRam:
			case MemoryType::MdVideoRam:
			case MemoryType::MdPaletteRam:
			case MemoryType::MdVScrollRam:
			case MemoryType::MdTmssRom:
				return CpuType::MdM68k;

			case MemoryType::MdZ80Memory:
			case MemoryType::MdZ80Ram:
				return CpuType::MdZ80;

			case MemoryType::McdMemory:
			case MemoryType::McdPrgRam:
			case MemoryType::McdWordRam:
			case MemoryType::McdBackupRam:
			case MemoryType::McdPcmRam:
			case MemoryType::McdCdcRam:
			case MemoryType::McdBios:
				return CpuType::McdM68k;

			case MemoryType::M32xMasterMemory:
			case MemoryType::M32xSdram:
			case MemoryType::M32xFrameBuffer:
			case MemoryType::M32xPalette:
			case MemoryType::M32xBootRom:
				return CpuType::M32xMaster;

			case MemoryType::M32xSlaveMemory:
				return CpuType::M32xSlave;

			case MemoryType::AtariMemory:
			case MemoryType::AtariPrgRom:
			case MemoryType::AtariWorkRam:
			case MemoryType::AtariCartRam:
			case MemoryType::AtariRiotRam:
				return CpuType::Atari;

			case MemoryType::LynxMemory:
			case MemoryType::LynxPrgRom:
			case MemoryType::LynxWorkRam:
			case MemoryType::LynxSaveRam:
			case MemoryType::LynxBootRom:
				return CpuType::Lynx;

			case MemoryType::NdsArm9Memory:
			case MemoryType::NdsPrgRom:
			case MemoryType::NdsMainRam:
			case MemoryType::NdsSharedWram:
			case MemoryType::NdsItcm:
			case MemoryType::NdsDtcm:
			case MemoryType::NdsVideoRam:
			case MemoryType::NdsPaletteRam:
			case MemoryType::NdsSpriteRam:
			case MemoryType::NdsSaveRam:
			case MemoryType::NdsArm9BootRom:
				return CpuType::NdsArm9;

			case MemoryType::NdsArm7Memory:
			case MemoryType::NdsArm7Wram:
			case MemoryType::NdsArm7BootRom:
				return CpuType::NdsArm7;

			case MemoryType::SaturnMasterMemory:
			case MemoryType::SaturnWorkRamHigh:
			case MemoryType::SaturnWorkRamLow:
			case MemoryType::SaturnVdp1Ram:
			case MemoryType::SaturnVdp1FrameBuffer:
			case MemoryType::SaturnVdp2Ram:
			case MemoryType::SaturnColorRam:
			case MemoryType::SaturnBackupRam:
			case MemoryType::SaturnCartRam:
			case MemoryType::SaturnBootRom:
				return CpuType::SaturnMaster;

			case MemoryType::SaturnSlaveMemory:
				return CpuType::SaturnSlave;

			case MemoryType::SaturnM68kMemory:
			case MemoryType::SaturnSoundRam:
				return CpuType::SaturnM68k;

			case MemoryType::DreamcastSh4Memory:
			case MemoryType::DreamcastWorkRam:
			case MemoryType::DreamcastVideoRam:
			case MemoryType::DreamcastBootRom:
			case MemoryType::DreamcastFlash:
				return CpuType::DreamcastSh4;

			case MemoryType::DreamcastArm7Memory:
			case MemoryType::DreamcastSoundRam:
				return CpuType::DreamcastArm7;

			case MemoryType::PsxMemory:
			case MemoryType::PsxWorkRam:
			case MemoryType::PsxScratchpad:
			case MemoryType::PsxVideoRam:
			case MemoryType::PsxSoundRam:
			case MemoryType::PsxMemoryCard1:
			case MemoryType::PsxMemoryCard2:
			case MemoryType::PsxBootRom:
				return CpuType::Psx;

			case MemoryType::N64Memory:
			case MemoryType::N64WorkRam:
			case MemoryType::N64PrgRom:
			case MemoryType::N64SaveRam:
			case MemoryType::N64ControllerPak1:
			case MemoryType::N64ControllerPak2:
			case MemoryType::N64ControllerPak3:
			case MemoryType::N64ControllerPak4:
			case MemoryType::N64PifRam:
				return CpuType::N64;

			case MemoryType::N64RspMemory:
			case MemoryType::N64RspDmem:
			case MemoryType::N64RspImem:
				return CpuType::N64Rsp;

			case MemoryType::ArcadeMemory:
			case MemoryType::ArcadePrgRom:
			case MemoryType::ArcadeWorkRam:
			case MemoryType::ArcadeVideoRam:
			case MemoryType::ArcadePaletteRam:
			case MemoryType::ArcadeGraphicsRom:
			case MemoryType::ArcadeEeprom:
				return CpuType::ArcadeM68k;

			case MemoryType::ArcadeZ80Memory:
			case MemoryType::ArcadeZ80Rom:
			case MemoryType::ArcadeZ80OpCodes:
			case MemoryType::ArcadeZ80Ram:
			case MemoryType::ArcadeSharedRam:
			case MemoryType::ArcadeSampleRom:
				return CpuType::ArcadeZ80;

			default:
				throw std::runtime_error("Invalid CPU type");
		}
	}

	static constexpr bool IsRelativeMemory(MemoryType memType)
	{
		return memType <= GetLastCpuMemoryType();
	}

	static constexpr MemoryType GetLastCpuMemoryType()
	{
		return MemoryType::ArcadeZ80Memory;
	}

	static constexpr bool IsPpuMemory(MemoryType memType)
	{
		switch(memType) {
			case MemoryType::SnesVideoRam:
			case MemoryType::SnesSpriteRam:
			case MemoryType::SnesCgRam:
			case MemoryType::GbVideoRam:
			case MemoryType::GbSpriteRam:

			case MemoryType::NesChrRam:
			case MemoryType::NesChrRom:
			case MemoryType::NesSpriteRam:
			case MemoryType::NesPaletteRam:
			case MemoryType::NesNametableRam:
			case MemoryType::NesSecondarySpriteRam:
			case MemoryType::NesPpuMemory:
				return true;

			case MemoryType::PceVideoRam:
			case MemoryType::PceVideoRamVdc2:
			case MemoryType::PcePaletteRam:
			case MemoryType::PceSpriteRam:
			case MemoryType::PceSpriteRamVdc2:
				return true;

			case MemoryType::SmsVideoRam:
			case MemoryType::SmsPaletteRam:
				return true;

			case MemoryType::GbaVideoRam:
			case MemoryType::GbaSpriteRam:
			case MemoryType::GbaPaletteRam:
				return true;

			case MemoryType::MdVideoRam:
			case MemoryType::MdPaletteRam:
			case MemoryType::MdVScrollRam:
				return true;

			case MemoryType::NdsVideoRam:
			case MemoryType::NdsPaletteRam:
			case MemoryType::NdsSpriteRam:
				return true;

			case MemoryType::SaturnVdp1Ram:
			case MemoryType::SaturnVdp1FrameBuffer:
			case MemoryType::SaturnVdp2Ram:
			case MemoryType::SaturnColorRam:
				return true;

			case MemoryType::DreamcastVideoRam:
				return true;

			case MemoryType::PsxVideoRam:
				return true;

			case MemoryType::ArcadeVideoRam:
			case MemoryType::ArcadePaletteRam:
			case MemoryType::ArcadeGraphicsRom:
				return true;

			default:
				return false;
		}
	}

	//Order of the bytes of the 16 and 32-bit values. The 68000, the SH-2 and the Nintendo 64 store the upper byte first.
	static constexpr bool IsBigEndian(MemoryType memType)
	{
		switch(memType) {
			case MemoryType::MdMemory:
			case MemoryType::MdPrgRom:
			case MemoryType::MdWorkRam:
			case MemoryType::MdSaveRam:
			case MemoryType::MdVideoRam:
			case MemoryType::MdTmssRom:
				//Not the palette and the vertical scroll RAM: they are arrays of 16-bit values in the emulator's own order
				return true;

			case MemoryType::McdMemory:
			case MemoryType::McdPrgRam:
			case MemoryType::McdWordRam:
			case MemoryType::McdBackupRam:
			case MemoryType::McdPcmRam:
			case MemoryType::McdCdcRam:
			case MemoryType::McdBios:
				return true;

			case MemoryType::M32xMasterMemory:
			case MemoryType::M32xSlaveMemory:
			case MemoryType::M32xSdram:
			case MemoryType::M32xFrameBuffer:
			case MemoryType::M32xBootRom:
				return true;

			case MemoryType::SaturnMasterMemory:
			case MemoryType::SaturnSlaveMemory:
			case MemoryType::SaturnM68kMemory:
			case MemoryType::SaturnWorkRamHigh:
			case MemoryType::SaturnWorkRamLow:
			case MemoryType::SaturnVdp1Ram:
			case MemoryType::SaturnVdp1FrameBuffer:
			case MemoryType::SaturnVdp2Ram:
			case MemoryType::SaturnColorRam:
			case MemoryType::SaturnSoundRam:
			case MemoryType::SaturnBackupRam:
			case MemoryType::SaturnCartRam:
			case MemoryType::SaturnBootRom:
				return true;

			case MemoryType::N64Memory:
			case MemoryType::N64RspMemory:
			case MemoryType::N64WorkRam:
			case MemoryType::N64RspDmem:
			case MemoryType::N64RspImem:
			case MemoryType::N64PrgRom:
			case MemoryType::N64SaveRam:
			case MemoryType::N64ControllerPak1:
			case MemoryType::N64ControllerPak2:
			case MemoryType::N64ControllerPak3:
			case MemoryType::N64ControllerPak4:
			case MemoryType::N64PifRam:
				return true;

			case MemoryType::ArcadeMemory:
			case MemoryType::ArcadePrgRom:
			case MemoryType::ArcadeWorkRam:
			case MemoryType::ArcadeVideoRam:
			case MemoryType::ArcadePaletteRam:
				return true;

			default:
				return false;
		}
	}

	static constexpr bool IsCartRom(MemoryType memType)
	{
		switch(memType) {
			case MemoryType::SnesPrgRom:
			case MemoryType::GbPrgRom:
			case MemoryType::NesPrgRom:
			case MemoryType::NesChrRom:
			case MemoryType::PcePrgRom:
			case MemoryType::DspDataRom:
			case MemoryType::DspProgramRom:
			case MemoryType::St018PrgRom:
			case MemoryType::St018DataRom:
			case MemoryType::SufamiTurboSecondCart:
			case MemoryType::SmsPrgRom:
			case MemoryType::GbaPrgRom:
			case MemoryType::WsPrgRom:
			case MemoryType::MdPrgRom:
			case MemoryType::AtariPrgRom:
			case MemoryType::LynxPrgRom:
			case MemoryType::NdsPrgRom:
			case MemoryType::N64PrgRom:
			case MemoryType::ArcadePrgRom:
			case MemoryType::ArcadeZ80Rom:
			case MemoryType::ArcadeZ80OpCodes:
			case MemoryType::ArcadeGraphicsRom:
			case MemoryType::ArcadeSampleRom:
				return true;

			default:
				return false;
		}
	}

	static constexpr bool IsRom(MemoryType memType)
	{
		if(IsCartRom(memType)) {
			return true;
		}

		switch(memType) {
			case MemoryType::GbBootRom:
			case MemoryType::SufamiTurboFirmware:
			case MemoryType::SpcRom:
			case MemoryType::SmsBootRom:
			case MemoryType::GbaBootRom:
			case MemoryType::WsBootRom:
			case MemoryType::MdTmssRom:
			case MemoryType::McdBios:
			case MemoryType::M32xBootRom:
			case MemoryType::NdsArm9BootRom:
			case MemoryType::NdsArm7BootRom:
			case MemoryType::SaturnBootRom:
			case MemoryType::DreamcastBootRom:
			case MemoryType::PsxBootRom:
				return true;

			default:
				return false;
		}
	}

	static constexpr bool IsVolatileRam(MemoryType memType)
	{
		if(IsRom(memType)) {
			return false;
		}

		switch(memType) {
			case MemoryType::NesSaveRam:
			case MemoryType::GbCartRam:
			case MemoryType::SnesSaveRam:
			case MemoryType::SufamiTurboSecondCartRam:
			case MemoryType::PceSaveRam:
			case MemoryType::SnesRegister:
			case MemoryType::SmsCartRam:
			case MemoryType::GbaSaveRam:
			case MemoryType::WsCartRam:
			case MemoryType::MdSaveRam:
			case MemoryType::McdBackupRam:
			case MemoryType::NdsSaveRam:
			case MemoryType::SaturnBackupRam:
			case MemoryType::SaturnCartRam:
			case MemoryType::DreamcastFlash:
			case MemoryType::PsxMemoryCard1:
			case MemoryType::PsxMemoryCard2:
			case MemoryType::N64SaveRam:
			case MemoryType::N64ControllerPak1:
			case MemoryType::N64ControllerPak2:
			case MemoryType::N64ControllerPak3:
			case MemoryType::N64ControllerPak4:
			case MemoryType::ArcadeEeprom:
				return false;

			default:
				return true;
		}
	}

	static constexpr CpuType GetLastCpuType()
	{
		return CpuType::ArcadeZ80;
	}

	//False for memory that can't contain code, and that is too big (the DS's cartridges have up to 512 MB) to store
	//the disassembly and the number of accesses of each byte
	static constexpr bool SupportsAccessInfo(MemoryType memType)
	{
		return (
			memType != MemoryType::NdsPrgRom && memType != MemoryType::NdsSaveRam && memType != MemoryType::SaturnVdp1FrameBuffer && memType != MemoryType::SaturnBackupRam &&
			(memType < MemoryType::DreamcastWorkRam || memType > MemoryType::DreamcastFlash) &&
			memType != MemoryType::PsxMemoryCard1 && memType != MemoryType::PsxMemoryCard2 &&
			(memType < MemoryType::N64WorkRam || memType > MemoryType::N64PifRam) &&
			memType != MemoryType::ArcadeGraphicsRom && memType != MemoryType::ArcadeSampleRom && memType != MemoryType::ArcadeEeprom);
	}

	//Memory that can contain code: the instructions that were run are stored for each byte
	static constexpr bool HasInstructions(MemoryType memType)
	{
		return (
			SupportsAccessInfo(memType) || memType == MemoryType::DreamcastWorkRam || memType == MemoryType::DreamcastSoundRam || memType == MemoryType::DreamcastBootRom ||
			memType == MemoryType::N64WorkRam || memType == MemoryType::N64RspDmem || memType == MemoryType::N64RspImem);
	}

	//The addresses that the debugger uses don't have the bits that only select how the memory is used: this adds the ones that games use
	static constexpr uint32_t GetDisplayAddress(CpuType cpuType, uint32_t address)
	{
		if(cpuType == CpuType::Psx) {
			return GetPsxAddress(address);
		} else if(cpuType == CpuType::N64) {
			return GetN64Address(address);
		}
		//Dreamcast: $8C010000 instead of $0C010000 (the registers that are inside the processor are above $E0000000)
		return cpuType == CpuType::DreamcastSh4 && address < 0x20000000 ? address | 0x80000000 : address;
	}

	//PlayStation: the memories that the processor can use follow each other in the debugger, without the empty spaces between them
	//(hundreds of megabytes) and without the copies: the work RAM ($80000000), the scratchpad with the registers of the console
	//($1F800000), and the BIOS ($BFC00000).
	static constexpr uint32_t PsxHardwarePosition = 0x200000;
	static constexpr uint32_t PsxBiosPosition = 0x210000;
	static constexpr uint32_t PsxMemorySize = 0x290000;

	static constexpr uint32_t GetPsxAddress(uint32_t position)
	{
		if(position < PsxHardwarePosition) {
			return 0x80000000 | position;
		} else if(position < PsxBiosPosition) {
			return 0x1F800000 + (position - PsxHardwarePosition);
		} else if(position < PsxMemorySize) {
			return 0xBFC00000 + (position - PsxBiosPosition);
		}
		return position;
	}

	//Returns the same value for a position, and a position that doesn't exist (above PsxMemorySize) for the other addresses
	static constexpr uint32_t GetPsxPosition(uint32_t address)
	{
		if(address < PsxMemorySize) {
			return address;
		} else if(address < 0xC0000000) {
			//The 3 upper bits only select how the memory is used (with the cache, etc.), and the work RAM has 4 copies
			address &= 0x1FFFFFFF;
			if(address < 0x800000) {
				return address & 0x1FFFFF;
			} else if(address >= 0x1F800000 && address < 0x1F810000) {
				return PsxHardwarePosition + (address - 0x1F800000);
			} else if(address >= 0x1FC00000 && address < 0x1FC80000) {
				return PsxBiosPosition + (address - 0x1FC00000);
			}
		}
		return 0x7FFFFFFF;
	}

	//Nintendo 64: the same. The work RAM ($80000000), the memories of the RSP ($A4000000), the registers (each part of the console has up
	//to 256 bytes of them), the PIF ($BFC00000), the memory for saves ($A8000000) and the cartridge ($B0000000).
	static constexpr uint32_t N64RspPosition = 0x800000;
	static constexpr uint32_t N64RspMemorySize = 0x2000;
	static constexpr uint32_t N64RegisterPosition = 0x802000;
	static constexpr uint32_t N64PifPosition = 0x803000;
	static constexpr uint32_t N64SavePosition = 0x820000;
	static constexpr uint32_t N64RomPosition = 0x1000000;
	static constexpr uint32_t N64MemorySize = 0x5000000;

	//SP, SP (program counter), DP, DP (tests), MI, VI, AI, PI, RI, SI, RDRAM
	static constexpr uint32_t N64RegisterAddresses[] = {
		0x04040000,
		0x04080000,
		0x04100000,
		0x04200000,
		0x04300000,
		0x04400000,
		0x04500000,
		0x04600000,
		0x04700000,
		0x04800000,
		0x03F00000
	};
	static constexpr uint32_t N64RegisterGroupCount = sizeof(N64RegisterAddresses) / sizeof(N64RegisterAddresses[0]);

	static constexpr uint32_t GetN64Address(uint32_t position)
	{
		if(position < N64RspPosition) {
			return 0x80000000 | position;
		} else if(position < N64RegisterPosition) {
			return 0xA4000000 + (position - N64RspPosition);
		} else if(position < N64RegisterPosition + N64RegisterGroupCount * 0x100) {
			return 0xA0000000 + N64RegisterAddresses[(position - N64RegisterPosition) >> 8] + (position & 0xFF);
		} else if(position >= N64PifPosition && position < N64PifPosition + 0x800) {
			return 0xBFC00000 + (position - N64PifPosition);
		} else if(position >= N64SavePosition && position < N64SavePosition + 0x20000) {
			return 0xA8000000 + (position - N64SavePosition);
		} else if(position >= N64RomPosition && position < N64MemorySize) {
			return 0xB0000000 + (position - N64RomPosition);
		}
		return position;
	}

	//Physical address -> position
	static constexpr uint32_t GetN64PhysicalPosition(uint32_t address)
	{
		if(address < 0x800000) {
			return address;
		} else if(address >= 0x10000000 && address < 0x14000000) {
			return N64RomPosition + (address - 0x10000000);
		} else if(address >= 0x04000000 && address < 0x04040000) {
			return N64RspPosition + (address & 0x1FFF);
		} else if(address >= 0x08000000 && address < 0x08020000) {
			return N64SavePosition + (address - 0x08000000);
		} else if(address >= 0x1FC00000 && address < 0x1FC00800) {
			return N64PifPosition + (address - 0x1FC00000);
		}
		for(uint32_t i = 0; i < N64RegisterGroupCount; i++) {
			if((address & ~0xFF) == N64RegisterAddresses[i]) {
				return N64RegisterPosition + (i << 8) + (address & 0xFF);
			}
		}
		return 0x7FFFFFFF;
	}

	//Returns the same value for a position, and a position that doesn't exist (above N64MemorySize) for the other addresses
	static constexpr uint32_t GetN64Position(uint32_t address)
	{
		if(address < N64MemorySize) {
			return address;
		}
		//$80000000: with the processor's cache, $A0000000: without
		return address >= 0x80000000 && address < 0xC0000000 ? GetN64PhysicalPosition(address & 0x1FFFFFFF) : 0x7FFFFFFF;
	}

	//The opposite, for the addresses that come from the user, a register or a script. Saturn: $26000000 is the same memory as $06000000
	//(without the cache).
	static constexpr uint32_t GetMemoryAddress(MemoryType memType, uint32_t address)
	{
		switch(memType) {
			case MemoryType::SaturnMasterMemory:
			case MemoryType::SaturnSlaveMemory: return address < 0x40000000 ? address & 0x07FFFFFF : address;
			case MemoryType::DreamcastSh4Memory: return address < 0xE0000000 ? address & 0x1FFFFFFF : address;
			case MemoryType::PsxMemory: return GetPsxPosition(address);
			case MemoryType::N64Memory: return GetN64Position(address);
			case MemoryType::N64RspMemory: return address >= 0x04000000 ? address & 0x1FFF : address; //$A4001000
			default: return address;
		}
	}

	static string AddressToHex(CpuType cpuType, int32_t address)
	{
		address = (int32_t)GetDisplayAddress(cpuType, address);
		int size = GetProgramCounterSize(cpuType);
		if(size == 4) {
			return HexUtilities::ToHex((uint16_t)address);
		} else if(size == 5) {
			return HexUtilities::ToHex20(address);
		} else if(size == 6) {
			return HexUtilities::ToHex24(address);
		} else if(size == 8) {
			return HexUtilities::ToHex32(address);
		} else {
			return HexUtilities::ToHex(address);
		}
	}

	static constexpr int GetMemoryTypeCount()
	{
		return (int)MemoryType::None + 1;
	}
};