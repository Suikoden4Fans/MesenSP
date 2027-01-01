//Addresses that the application shows and that the user types (mise run test:ui-addresses): GetAddress, GetPosition... in
//UI/Interop/MemoryTypeExtensions.cs, and GetDisplayAddress in CpuTypeExtensions.cs. The debugger's core only knows the positions.
using Mesen.Interop;
using System;
using System.Linq;

namespace Mesen.Interop
{
	//The rest of the application isn't needed
	public struct RomInfo
	{
		public RomFormat Format;
	}

	public static class EmuApi
	{
		public static RomInfo GetRomInfo() { return new(); }
	}

	public static class DebugApi
	{
		public static int GetMemorySize(MemoryType memType)
		{
			return memType switch {
				MemoryType.SaturnMasterMemory or MemoryType.SaturnSlaveMemory => 0x08000000,
				MemoryType.SaturnWorkRamHigh or MemoryType.SaturnWorkRamLow => 0x100000,
				MemoryType.SaturnCartRam => 0x400000,
				MemoryType.DreamcastSh4Memory => 0x10000000,
				MemoryType.DreamcastArm7Memory => 0x1000000,
				MemoryType.DreamcastWorkRam => 0x1000000,
				MemoryType.DreamcastVideoRam => 0x800000,
				MemoryType.DreamcastSoundRam or MemoryType.DreamcastBootRom => 0x200000,
				MemoryType.DreamcastFlash => 0x20000,
				MemoryType.PsxMemory => (int)PsxMemoryMap.Size,
				MemoryType.PsxWorkRam => 0x200000,
				MemoryType.PsxScratchpad => 0x400,
				MemoryType.PsxVideoRam => 0x100000,
				MemoryType.PsxSoundRam or MemoryType.PsxBootRom => 0x80000,
				MemoryType.PsxMemoryCard1 or MemoryType.PsxMemoryCard2 => 0x20000,
				MemoryType.N64Memory => (int)N64MemoryMap.Size,
				MemoryType.N64RspMemory => 0x2000,
				MemoryType.N64WorkRam => 0x800000,
				MemoryType.N64RspDmem or MemoryType.N64RspImem => 0x1000,
				MemoryType.N64PrgRom => 0x2000000,
				MemoryType.N64PifRam => 0x40,
				MemoryType.ArcadeMemory => 0x1000000,
				MemoryType.ArcadeWorkRam => 0x10000,
				MemoryType.ArcadeVideoRam => 0x30000,
				MemoryType.ArcadeZ80Ram => 0x800,
				_ => 0x10000
			};
		}
	}
}

static class Program
{
	private static int _count = 0;
	private static int _errors = 0;

	private static void Check(string name, string actual, string expected)
	{
		_count++;
		if(actual != expected) {
			_errors++;
			Console.WriteLine($"{name}: {actual} instead of {expected}");
		}
	}

	private static void Check(string name, UInt32 actual, UInt32 expected)
	{
		Check(name, actual.ToString("X8"), expected.ToString("X8"));
	}

	static int Main()
	{
		//What is shown can be typed again, for all the memories
		foreach(MemoryType memType in Enum.GetValues<MemoryType>().Where(type => type != MemoryType.None)) {
			UInt32 last = (UInt32)DebugApi.GetMemorySize(memType) - 1;
			foreach(UInt32 position in new UInt32[] { 0, 1, Math.Min(0x1234, last), last }) {
				string text = memType.GetAddressText((int)position);
				Check($"{memType} {position:X}", memType.GetPosition(Convert.ToUInt32(text, 16)), position);
				Check($"{memType} {position:X}, address", memType.GetAddress(position), Convert.ToUInt32(text, 16));
			}
			Check(memType + ", last position", memType.IsValidPosition(last).ToString(), "True");
			Check(memType + ", after the last position", memType.IsValidPosition(last + 1).ToString(), "False");
		}

		//Dreamcast: the 3 upper bits only select how the memory is used
		MemoryType sh4 = MemoryType.DreamcastSh4Memory;
		foreach(UInt32 bits in new UInt32[] { 0, 0x80000000, 0xA0000000, 0xC0000000 }) {
			Check($"SH-4 {bits:X}", sh4.GetPosition(bits + 0x0C010000), 0x0C010000);
			Check($"work RAM {bits:X}", MemoryType.DreamcastWorkRam.GetPosition(bits + 0x0C010000), 0x10000);
			Check($"sound RAM {bits:X}", MemoryType.DreamcastSoundRam.GetPosition(bits + 0x00801000), 0x1000);
		}
		Check("work RAM", MemoryType.DreamcastWorkRam.GetAddressText(0x230000), "8C230000");
		Check("video RAM", MemoryType.DreamcastVideoRam.GetAddressText(0x100), "A4000100");
		Check("sound RAM", MemoryType.DreamcastSoundRam.GetAddressText(0x100), "A0800100");
		Check("SH-4", sh4.GetAddressText(0x0C230000), "8C230000");
		Check("ARM7", MemoryType.DreamcastArm7Memory.GetAddressText(0x1000, "X6"), "001000");
		//...except for the registers that are inside the processor
		Check("register", sh4.GetPosition(0xFF000028), 0xFF000028);
		Check("register, text", sh4.GetAddressText(unchecked((int)0xFF000028)), "FF000028");
		Check("register, valid", sh4.IsValidPosition(0xFF000028).ToString(), "True");
		Check("register, other processor", MemoryType.DreamcastArm7Memory.IsValidPosition(0xFF000028).ToString(), "False");
		//Another type of memory with the same address
		Check("SH-4 to work RAM", MemoryType.DreamcastWorkRam.ConvertAddress(0x8C230000, 0x0C230000), 0x8C230000);
		Check("work RAM to SH-4", sh4.ConvertAddress(0x8C230000, 0x230000), 0x8C230000);

		//Addresses in the code, the call stack...
		Check("code of the SH-4", CpuType.DreamcastSh4.GetAddressText(0x0C010000), "8C010000");
		Check("code of the SH-4, registers", CpuType.DreamcastSh4.GetAddressText(0xE0230100), "E0230100");
		Check("code of the SH-4, no address", CpuType.DreamcastSh4.GetAddressText(-1), "FFFFFFFF");
		Check("code of the ARM7", CpuType.DreamcastArm7.GetAddressText(0x140), "000140");
		Check("code of the SNES", CpuType.Snes.GetAddressText(0x8000), "008000");
		Check("code of the NES", CpuType.Nes.GetAddressText(0xC000), "C000");
		Check("code of the Saturn", CpuType.SaturnMaster.GetAddressText(0x06004000), "06004000");

		//Saturn: $26000000 is $06000000 without the cache
		Check("SH-2 without the cache", MemoryType.SaturnMasterMemory.GetPosition(0x26004000), 0x06004000);
		Check("SH-2", MemoryType.SaturnSlaveMemory.GetPosition(0x06004000), 0x06004000);
		Check("SH-2 to work RAM", MemoryType.SaturnWorkRamHigh.ConvertAddress(0x06004000, 0x06004000), 0x06004000);

		//PlayStation: the processor's memories follow each other, and the 3 upper bits only select how the memory is used
		MemoryType psx = MemoryType.PsxMemory;
		foreach(UInt32 bits in new UInt32[] { 0, 0x80000000, 0xA0000000 }) {
			foreach(UInt32 copy in new UInt32[] { 0, 0x200000, 0x400000, 0x600000 }) {
				if(bits != 0 || copy == 0) { //Without the upper bits, the copies of the RAM are positions of the other memories
					Check($"work RAM, copy {bits + copy:X}", psx.GetPosition(bits + copy + 0x12345), 0x12345);
				}
			}
			Check($"work RAM {bits:X}", MemoryType.PsxWorkRam.GetPosition(bits + 0x12345), 0x12345);
			Check($"scratchpad {bits:X}", psx.GetPosition(bits + 0x1F800010), PsxMemoryMap.HardwarePosition + 0x10);
			Check($"register {bits:X}", psx.GetPosition(bits + 0x1F801814), PsxMemoryMap.HardwarePosition + 0x1814);
			Check($"BIOS {bits:X}", psx.GetPosition(bits + 0x1FC00180), PsxMemoryMap.BiosPosition + 0x180);
			Check($"BIOS alone {bits:X}", MemoryType.PsxBootRom.GetPosition(bits + 0x1FC00180), 0x180);
		}
		Check("work RAM, text", MemoryType.PsxWorkRam.GetAddressText(0x100), "80000100");
		Check("work RAM of the processor, text", psx.GetAddressText(0x100), "80000100");
		Check("scratchpad, text", MemoryType.PsxScratchpad.GetAddressText(0x100), "1F800100");
		Check("register, text", psx.GetAddressText((int)PsxMemoryMap.HardwarePosition + 0x1814), "1F801814");
		Check("BIOS, text", psx.GetAddressText((int)PsxMemoryMap.BiosPosition), "BFC00000");
		Check("BIOS alone, text", MemoryType.PsxBootRom.GetAddressText(0), "BFC00000");
		Check("video RAM, text", MemoryType.PsxVideoRam.GetAddressText(0x100, "X6"), "000100");
		Check("code of the PlayStation", CpuType.Psx.GetAddressText(0x10000), "80010000");
		Check("code of the BIOS", CpuType.Psx.GetAddressText((int)PsxMemoryMap.BiosPosition + 0x180), "BFC00180");
		Check("no memory there", psx.IsValidPosition(psx.GetPosition(0x90000000)).ToString(), "False");
		Check("registers of the cache", psx.IsValidPosition(psx.GetPosition(0xFFFE0130)).ToString(), "False");

		//Nintendo 64: the same, with more memories
		MemoryType n64 = MemoryType.N64Memory;
		foreach(UInt32 bits in new UInt32[] { 0x80000000, 0xA0000000 }) {
			Check($"N64: work RAM {bits:X}", n64.GetPosition(bits + 0x712345), 0x712345);
			Check($"N64: work RAM alone {bits:X}", MemoryType.N64WorkRam.GetPosition(bits + 0x712345), 0x712345);
			Check($"N64: RSP {bits:X}", n64.GetPosition(bits + 0x04001010), N64MemoryMap.RspPosition + 0x1010);
			Check($"N64: RSP alone {bits:X}", MemoryType.N64RspMemory.GetPosition(bits + 0x04001010), 0x1010);
			Check($"N64: code of the RSP {bits:X}", MemoryType.N64RspImem.GetPosition(bits + 0x04001010), 0x10);
			Check($"N64: register {bits:X}", n64.GetPosition(bits + 0x04400010), N64MemoryMap.RegisterPosition + 0x510);
			Check($"N64: first register {bits:X}", n64.GetPosition(bits + 0x04040000), N64MemoryMap.RegisterPosition);
			Check($"N64: cartridge {bits:X}", n64.GetPosition(bits + 0x10000040), N64MemoryMap.RomPosition + 0x40);
			Check($"N64: cartridge alone {bits:X}", MemoryType.N64PrgRom.GetPosition(bits + 0x10000040), 0x40);
			Check($"N64: saves {bits:X}", n64.GetPosition(bits + 0x08000100), N64MemoryMap.SavePosition + 0x100);
			Check($"N64: PIF {bits:X}", n64.GetPosition(bits + 0x1FC007C0), N64MemoryMap.PifPosition + 0x7C0);
			Check($"N64: PIF alone {bits:X}", MemoryType.N64PifRam.GetPosition(bits + 0x1FC007C4), 4);
		}
		foreach(UInt32 position in new UInt32[] { 0, 0x7FFFFF, N64MemoryMap.RspPosition, 0x801FFF, N64MemoryMap.RegisterPosition, 0x802AFF, N64MemoryMap.PifPosition, N64MemoryMap.SavePosition, N64MemoryMap.RomPosition, N64MemoryMap.Size - 1 }) {
			Check($"N64: position {position:X}", n64.GetPosition(n64.GetAddress(position)), position);
		}
		Check("N64: work RAM, text", n64.GetAddressText(0x100), "80000100");
		Check("N64: RSP, text", n64.GetAddressText((int)N64MemoryMap.RspPosition + 0x1000), "A4001000");
		Check("N64: register, text", n64.GetAddressText((int)N64MemoryMap.RegisterPosition + 0x304), "A4200004");
		Check("N64: RDRAM register, text", n64.GetAddressText((int)N64MemoryMap.RegisterPosition + 0xA00), "A3F00000");
		Check("N64: cartridge, text", MemoryType.N64PrgRom.GetAddressText(0x40), "B0000040");
		Check("N64: memory of the RSP, text", MemoryType.N64RspMemory.GetAddressText(0x1010, "X4"), "1010");
		Check("code of the Nintendo 64", CpuType.N64.GetAddressText(0x246000), "80246000");
		Check("N64: no memory there", n64.IsValidPosition(n64.GetPosition(0x84900000)).ToString(), "False");

		//Arcade: the addresses of the 68000 and of the Z80
		Check("arcade: work RAM", MemoryType.ArcadeWorkRam.GetPosition(0xFF83E8), 0x83E8);
		Check("arcade: work RAM, position", MemoryType.ArcadeWorkRam.GetPosition(0x83E8), 0x83E8);
		Check("arcade: work RAM, text", MemoryType.ArcadeWorkRam.GetAddressText(0x83E8), "FF83E8");
		Check("arcade: graphics RAM, text", MemoryType.ArcadeVideoRam.GetAddressText(0x1000), "901000");
		Check("arcade: Z80 RAM, text", MemoryType.ArcadeZ80Ram.GetAddressText(0x7FF), "D7FF");
		Check("arcade: memory of the 68000, text", MemoryType.ArcadeMemory.GetAddressText(0x800140, "X6"), "800140");
		Check("arcade: code of the 68000", CpuType.ArcadeM68k.GetAddressText(0x1000), "001000");
		Check("arcade: code of the Z80", CpuType.ArcadeZ80.GetAddressText(0x38), "0038");
		Check("arcade: frozen work RAM", MemoryType.ArcadeWorkRam.GetFreezeAddressOffset(), 0xFF0000);

		Console.WriteLine($"Addresses: {_count} checks, {_errors} errors");
		return _errors == 0 ? 0 : 1;
	}
}
