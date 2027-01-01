using System;
using System.Runtime.InteropServices;

namespace Mesen.Interop;

//Mirrors the structures in Core/N64/N64Types.h
public struct N64CpuState : BaseState
{
	public UInt64 CycleCount;

	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt64[] R;
	public UInt64 HI;
	public UInt64 LO;
	public UInt64 PC;

	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt64[] Cop0;

	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt64[] F;
	public UInt32 FpuControl;

	[MarshalAs(UnmanagedType.I1)] public bool LoadLinked;
	[MarshalAs(UnmanagedType.I1)] public bool IsDelaySlot;
}

public struct N64RspState : BaseState
{
	public UInt64 CycleCount;

	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt32[] R;
	public UInt32 PC;

	//8 values for each of the 32 registers
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32 * 8)]
	public UInt16[] V;
	//Upper, middle and lower part
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 3 * 8)]
	public UInt16[] Accumulator;
	public UInt16 VCO;
	public UInt16 VCC;
	public byte VCE;

	public UInt32 Status;
	public UInt32 DmaMemoryAddress;
	public UInt32 DmaRamAddress;

	[MarshalAs(UnmanagedType.I1)] public bool IsDelaySlot;
	[MarshalAs(UnmanagedType.I1)] public bool Halted;
}

public struct N64PpuState : BaseState
{
	public UInt32 FrameCount;
	public UInt32 Scanline;
	public UInt32 Cycle;
}
