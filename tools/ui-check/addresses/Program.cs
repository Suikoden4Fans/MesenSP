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
			foreach(UInt32 position in new UInt32[] { 0, 1, 0x1234, last }) {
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

		Console.WriteLine($"Addresses: {_count} checks, {_errors} errors");
		return _errors == 0 ? 0 : 1;
	}
}
