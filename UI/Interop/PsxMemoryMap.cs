using System;

namespace Mesen.Interop;

/// <summary>
/// PlayStation: the memories that the processor can use follow each other in the debugger, without the empty spaces between them and
/// without the copies: the work RAM ($80000000), the scratchpad with the registers of the console ($1F800000), and the BIOS ($BFC00000).
/// Same as GetPsxAddress and GetPsxPosition in Core/Debugger/DebugUtilities.h.
/// </summary>
public static class PsxMemoryMap
{
	public const UInt32 HardwarePosition = 0x200000;
	public const UInt32 BiosPosition = 0x210000;
	public const UInt32 Size = 0x290000;

	/// <summary>Returns the address that games use for this position</summary>
	public static UInt32 GetAddress(UInt32 position)
	{
		return position switch {
			< HardwarePosition => 0x80000000 | position,
			< BiosPosition => 0x1F800000 + (position - HardwarePosition),
			< Size => 0xBFC00000 + (position - BiosPosition),
			_ => position
		};
	}

	/// <summary>Returns the same value for a position, and a position that doesn't exist for the other addresses</summary>
	public static UInt32 GetPosition(UInt32 address)
	{
		if(address < Size) {
			return address;
		} else if(address < 0xC0000000) {
			//The 3 upper bits only select how the memory is used (with the cache, etc.), and the work RAM has 4 copies
			address &= 0x1FFFFFFF;
			if(address < 0x800000) {
				return address & 0x1FFFFF;
			} else if(address is >= 0x1F800000 and < 0x1F810000) {
				return HardwarePosition + (address - 0x1F800000);
			} else if(address is >= 0x1FC00000 and < 0x1FC80000) {
				return BiosPosition + (address - 0x1FC00000);
			}
		}
		return 0x7FFFFFFF;
	}
}
