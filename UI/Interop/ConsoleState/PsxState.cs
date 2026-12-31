using System;
using System.Runtime.InteropServices;

namespace Mesen.Interop;

//Mirrors the structures in Core/PSX/PsxTypes.h
public struct PsxCpuState : BaseState
{
	public UInt64 CycleCount;

	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt32[] R;
	public UInt32 HI;
	public UInt32 LO;
	public UInt32 PC;

	//Coprocessor 0
	public UInt32 SR;
	public UInt32 CAUSE;
	public UInt32 EPC;
	public UInt32 BADA;
	public UInt32 BPC;
	public UInt32 BDA;
	public UInt32 TAR;
	public UInt32 DCIC;
	public UInt32 BDAM;
	public UInt32 BPCM;

	//Coprocessor 2 (GTE)
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt32[] GteData;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
	public UInt32[] GteControl;

	public UInt32 LoadValue;
	public byte LoadRegister;

	[MarshalAs(UnmanagedType.I1)] public bool IsDelaySlot;
	[MarshalAs(UnmanagedType.I1)] public bool Halted;
}

public struct PsxPpuState : BaseState
{
	public UInt32 FrameCount;
	public UInt32 Scanline;
	public UInt32 Cycle;
}
