using System;
using System.Runtime.InteropServices;

namespace Mesen.Interop;

//Mirrors the structures in Core/Arcade/ArcadeTypes.h. The processors are shown like the Mega Drive's.
public struct ArcadeVideoState : BaseState
{
	public UInt32 FrameCount;
	public UInt16 Scanline;
	public UInt16 Cycle;

	//CPS-A and CPS-B
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt16[] RegistersA;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt16[] RegistersB;
}
