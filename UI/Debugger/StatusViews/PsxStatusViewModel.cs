using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace Mesen.Debugger.StatusViews
{
	public partial class PsxRegister : ViewModelBase
	{
		public string Label { get; }
		public bool IsReadOnly { get; }
		[ObservableProperty] public partial UInt32 Value { get; set; }

		public PsxRegister(string name, bool isReadOnly = false)
		{
			Label = name + ":";
			IsReadOnly = isReadOnly;
		}
	}

	//Processor of the PlayStation (R3000A), with its coprocessor for 3D calculations (GTE)
	public partial class PsxStatusViewModel : BaseConsoleStatusViewModel
	{
		//Columns of the view. The first register is always 0: its place is used by the program counter.
		public List<PsxRegister> Registers1 { get; } = CreateRegisters("PC", "AT", "V0", "V1", "A0", "A1", "A2", "A3");
		public List<PsxRegister> Registers2 { get; } = CreateRegisters("T0", "T1", "T2", "T3", "T4", "T5", "T6", "T7");
		public List<PsxRegister> Registers3 { get; } = CreateRegisters("S0", "S1", "S2", "S3", "S4", "S5", "S6", "S7");
		public List<PsxRegister> Registers4 { get; } = CreateRegisters("T8", "T9", "K0", "K1", "GP", "SP", "FP", "RA");

		public List<PsxRegister> GteData1 { get; } = CreateRegisters("VXY0", "VZ0", "VXY1", "VZ1", "VXY2", "VZ2", "RGBC", "OTZ");
		public List<PsxRegister> GteData2 { get; } = [.. CreateRegisters("IR0", "IR1", "IR2", "IR3", "SXY0", "SXY1", "SXY2"), new PsxRegister("SXYP", true)];
		public List<PsxRegister> GteData3 { get; } = CreateRegisters("SZ0", "SZ1", "SZ2", "SZ3", "RGB0", "RGB1", "RGB2", "RES1");
		public List<PsxRegister> GteData4 { get; } = [.. CreateRegisters("MAC0", "MAC1", "MAC2", "MAC3", "IRGB"), new PsxRegister("ORGB", true), new PsxRegister("LZCS"), new PsxRegister("LZCR", true)];
		public List<PsxRegister> GteControl1 { get; } = CreateRegisters("R11R12", "R13R21", "R22R23", "R31R32", "R33", "TRX", "TRY", "TRZ");
		public List<PsxRegister> GteControl2 { get; } = CreateRegisters("L11L12", "L13L21", "L22L23", "L31L32", "L33", "RBK", "GBK", "BBK");
		public List<PsxRegister> GteControl3 { get; } = CreateRegisters("LR1LR2", "LR3LG1", "LG2LG3", "LB1LB2", "LB3", "RFC", "GFC", "BFC");
		public List<PsxRegister> GteControl4 { get; } = CreateRegisters("OFX", "OFY", "H", "DQA", "DQB", "ZSF3", "ZSF4", "FLAG");

		private readonly List<PsxRegister> _r;
		private readonly List<PsxRegister> _gteData;
		private readonly List<PsxRegister> _gteControl;

		[ObservableProperty] public partial UInt32 RegHI { get; set; }
		[ObservableProperty] public partial UInt32 RegLO { get; set; }

		//Value that was read from the memory: it goes into its register after the next instruction
		[ObservableProperty] public partial string Loading { get; private set; } = "";
		[ObservableProperty] public partial bool IsDelaySlot { get; set; }

		[ObservableProperty] public partial UInt32 RegSR { get; set; }
		[ObservableProperty] public partial byte IntMask { get; set; }
		[ObservableProperty] public partial bool FlagIEc { get; set; }
		[ObservableProperty] public partial bool FlagKUc { get; set; }
		[ObservableProperty] public partial bool FlagIEp { get; set; }
		[ObservableProperty] public partial bool FlagKUp { get; set; }
		[ObservableProperty] public partial bool FlagIEo { get; set; }
		[ObservableProperty] public partial bool FlagKUo { get; set; }
		[ObservableProperty] public partial bool FlagIsC { get; set; }
		[ObservableProperty] public partial bool FlagBEV { get; set; }
		[ObservableProperty] public partial bool FlagCU2 { get; set; }

		[ObservableProperty] public partial UInt32 RegCAUSE { get; set; }
		[ObservableProperty] public partial UInt32 RegEPC { get; set; }
		[ObservableProperty] public partial string Exception { get; private set; } = "none";

		[ObservableProperty] public partial UInt16 Scanline { get; set; }
		[ObservableProperty] public partial UInt16 Cycle { get; set; }
		[ObservableProperty] public partial string StackPreview { get; private set; } = "";

		//Changes each time that the user changes a register
		[ObservableProperty] public partial int ChangeCount { get; private set; }

		private const UInt32 SrFlags = 0x4041FF3F;
		private const int StackPointer = 29;

		public PsxStatusViewModel()
		{
			_r = [.. Registers1, .. Registers2, .. Registers3, .. Registers4];
			_gteData = [.. GteData1, .. GteData2, .. GteData3, .. GteData4];
			_gteControl = [.. GteControl1, .. GteControl2, .. GteControl3, .. GteControl4];

			foreach(PsxRegister register in _r.Concat(_gteData).Concat(_gteControl)) {
				register.PropertyChanged += (s, e) => ChangeCount++;
			}

			bool preventUpdate = false;
			this.ObserveProp([nameof(FlagIEc), nameof(FlagKUc), nameof(FlagIEp), nameof(FlagKUp), nameof(FlagIEo), nameof(FlagKUo), nameof(FlagIsC), nameof(FlagBEV), nameof(FlagCU2), nameof(IntMask)], () => {
				if(!preventUpdate) {
					RegSR = (RegSR & ~SrFlags) | (FlagIEc ? 0x1u : 0) | (FlagKUc ? 0x2u : 0) | (FlagIEp ? 0x4u : 0) | (FlagKUp ? 0x8u : 0) | (FlagIEo ? 0x10u : 0) | (FlagKUo ? 0x20u : 0) |
						((UInt32)IntMask << 8) | (FlagIsC ? 0x10000u : 0) | (FlagBEV ? 0x400000u : 0) | (FlagCU2 ? 0x40000000u : 0);
				}
			});
			this.ObserveProp(nameof(RegSR), () => {
				preventUpdate = true;
				FlagIEc = (RegSR & 0x1) != 0;
				FlagKUc = (RegSR & 0x2) != 0;
				FlagIEp = (RegSR & 0x4) != 0;
				FlagKUp = (RegSR & 0x8) != 0;
				FlagIEo = (RegSR & 0x10) != 0;
				FlagKUo = (RegSR & 0x20) != 0;
				FlagIsC = (RegSR & 0x10000) != 0;
				FlagBEV = (RegSR & 0x400000) != 0;
				FlagCU2 = (RegSR & 0x40000000) != 0;
				IntMask = (byte)((RegSR >> 8) & 0xFF);
				preventUpdate = false;
			});

			this.ObserveProp([nameof(RegCAUSE), nameof(RegEPC)], () => Exception = GetExceptionName(RegCAUSE, RegEPC));
		}

		private static List<PsxRegister> CreateRegisters(params string[] names)
		{
			return names.Select(name => new PsxRegister(name)).ToList();
		}

		private static void Show(List<PsxRegister> registers, UInt32[] values)
		{
			for(int i = 0; i < registers.Count; i++) {
				registers[i].Value = values[i];
			}
		}

		private static UInt32[] GetValues(List<PsxRegister> registers)
		{
			return registers.Select(register => register.Value).ToArray();
		}

		//Last exception
		private static string GetExceptionName(UInt32 cause, UInt32 returnAddress)
		{
			if(cause == 0 && returnAddress == 0) {
				return "none";
			}

			uint code = (cause >> 2) & 0x1F;
			string name = code switch {
				0 => "Interrupt",
				4 => "Wrong address (read)",
				5 => "Wrong address (write)",
				6 => "Bus error (instruction)",
				7 => "Bus error (data)",
				8 => "SYSCALL",
				9 => "BREAK",
				10 => "Unknown instruction",
				11 => "Coprocessor not usable",
				12 => "Overflow",
				_ => "$" + code.ToString("X2")
			};
			return (cause & 0x80000000) != 0 ? name + ", in a delay slot" : name;
		}

		//The values at the stack pointer, until the end of the memory that contains it
		private static string GetStackPreview(UInt32 stackPointer)
		{
			UInt32 start = PsxMemoryMap.GetPosition(stackPointer) & 0xFFFFFFFC;
			UInt32 end = start switch {
				< PsxMemoryMap.HardwarePosition => PsxMemoryMap.HardwarePosition,
				< PsxMemoryMap.HardwarePosition + 0x400 => PsxMemoryMap.HardwarePosition + 0x400,
				_ => 0
			};
			if(start >= end) {
				return "";
			}

			byte[] values = DebugApi.GetMemoryValues(MemoryType.PsxMemory, start, Math.Min(end, start + 30 * 4) - 1);
			StringBuilder sb = new StringBuilder();
			for(int i = 0; i + 3 < values.Length; i += 4) {
				sb.Append($"${BitConverter.ToUInt32(values, i):X8} ");
			}
			return sb.ToString();
		}

		protected override void InternalUpdateUiState()
		{
			PsxCpuState cpu = DebugApi.GetCpuState<PsxCpuState>(CpuType.Psx);
			UpdateCycleCount(cpu.CycleCount);
			Show(_r, [cpu.PC, .. cpu.R[1..]]);
			Show(_gteData, cpu.GteData);
			Show(_gteControl, cpu.GteControl);
			RegHI = cpu.HI;
			RegLO = cpu.LO;
			RegSR = cpu.SR;
			RegCAUSE = cpu.CAUSE;
			RegEPC = cpu.EPC;
			Loading = cpu.LoadRegister is > 0 and < 32 ? $"{_r[cpu.LoadRegister].Label} ${cpu.LoadValue:X8}" : "";
			IsDelaySlot = cpu.IsDelaySlot;

			PsxPpuState ppu = DebugApi.GetPpuState<PsxPpuState>(CpuType.Psx);
			Scanline = (UInt16)ppu.Scanline;
			Cycle = (UInt16)ppu.Cycle;

			StackPreview = GetStackPreview(cpu.R[StackPointer]);
		}

		protected override void InternalUpdateConsoleState()
		{
			PsxCpuState cpu = DebugApi.GetCpuState<PsxCpuState>(CpuType.Psx);
			cpu.PC = _r[0].Value;
			cpu.R = [0, .. GetValues(_r)[1..]];
			cpu.HI = RegHI;
			cpu.LO = RegLO;
			cpu.SR = RegSR;
			cpu.CAUSE = RegCAUSE;
			cpu.EPC = RegEPC;
			cpu.GteData = GetValues(_gteData);
			cpu.GteControl = GetValues(_gteControl);
			DebugApi.SetCpuState(cpu, CpuType.Psx);
		}
	}
}
