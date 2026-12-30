using System;
using System.Runtime.InteropServices;

namespace Mesen.Interop;

//Mirrors the structures in Core/Dreamcast/DreamcastTypes.h
public struct DreamcastSh4State : BaseState
{
	public UInt64 CycleCount;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
	public UInt32[] R;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 8)]
	public UInt32[] Bank;
	public UInt32 PC;
	public UInt32 PR;
	public UInt32 GBR;
	public UInt32 VBR;
	public UInt32 MACH;
	public UInt32 MACL;
	public UInt32 SR;
	public UInt32 SSR;
	public UInt32 SPC;
	public UInt32 SGR;
	public UInt32 DBR;

	//Floating point: the bits of each value
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
	public UInt32[] FR;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
	public UInt32[] XF;
	public UInt32 FPUL;
	public UInt32 FPSCR;
}

public struct DreamcastArm7State : BaseState
{
	public UInt64 CycleCount;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
	public UInt32[] R;
	public UInt32 CPSR;
	public UInt32 SPSR;
	[MarshalAs(UnmanagedType.I1)] public bool Stopped;
}

public struct DreamcastPpuState : BaseState
{
	public UInt32 FrameCount;
	public UInt32 Scanline;
	public UInt32 Cycle;
}
