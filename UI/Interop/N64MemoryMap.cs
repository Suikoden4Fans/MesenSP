using System;

namespace Mesen.Interop;

/// <summary>
/// Nintendo 64: the memories that the processor can use follow each other in the debugger, without the empty spaces between them and
/// without the copies: the work RAM ($80000000), the memories of the RSP ($A4000000), the registers (each part of the console has up to
/// 256 bytes of them), the PIF ($BFC00000), the memory for saves ($A8000000) and the cartridge ($B0000000).
/// Same as GetN64Address and GetN64Position in Core/Debugger/DebugUtilities.h.
/// </summary>
public static class N64MemoryMap
{
	public const UInt32 RspPosition = 0x800000;
	public const UInt32 RegisterPosition = 0x802000;
	public const UInt32 PifPosition = 0x803000;
	public const UInt32 SavePosition = 0x820000;
	public const UInt32 RomPosition = 0x1000000;
	public const UInt32 Size = 0x5000000;

	//SP, SP (program counter), DP, DP (tests), MI, VI, AI, PI, RI, SI, RDRAM
	private static readonly UInt32[] _registers = {
		0x04040000, 0x04080000, 0x04100000, 0x04200000, 0x04300000, 0x04400000, 0x04500000, 0x04600000, 0x04700000, 0x04800000, 0x03F00000
	};

	/// <summary>Returns the address that games use for this position</summary>
	public static UInt32 GetAddress(UInt32 position)
	{
		return position switch {
			< RspPosition => 0x80000000 | position,
			< RegisterPosition => 0xA4000000 + (position - RspPosition),
			_ when position < RegisterPosition + _registers.Length * 0x100 => 0xA0000000 + _registers[(position - RegisterPosition) >> 8] + (position & 0xFF),
			>= PifPosition and < PifPosition + 0x800 => 0xBFC00000 + (position - PifPosition),
			>= SavePosition and < SavePosition + 0x20000 => 0xA8000000 + (position - SavePosition),
			>= RomPosition and < Size => 0xB0000000 + (position - RomPosition),
			_ => position
		};
	}

	/// <summary>Returns the same value for a position, and a position that doesn't exist for the other addresses</summary>
	public static UInt32 GetPosition(UInt32 address)
	{
		if(address < Size) {
			return address;
		} else if(address is >= 0x80000000 and < 0xC0000000) {
			//$80000000: with the processor's cache, $A0000000: without
			address &= 0x1FFFFFFF;
			if(address < 0x800000) {
				return address;
			} else if(address is >= 0x10000000 and < 0x14000000) {
				return RomPosition + (address - 0x10000000);
			} else if(address is >= 0x04000000 and < 0x04040000) {
				return RspPosition + (address & 0x1FFF);
			} else if(address is >= 0x08000000 and < 0x08020000) {
				return SavePosition + (address - 0x08000000);
			} else if(address is >= 0x1FC00000 and < 0x1FC00800) {
				return PifPosition + (address - 0x1FC00000);
			}

			int index = Array.IndexOf(_registers, address & 0xFFFFFF00);
			if(index >= 0) {
				return RegisterPosition + ((UInt32)index << 8) + (address & 0xFF);
			}
		}
		return 0x7FFFFFFF;
	}
}
