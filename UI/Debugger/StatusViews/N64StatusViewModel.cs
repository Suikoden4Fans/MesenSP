using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.ViewModels;
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;

namespace Mesen.Debugger.StatusViews
{
	//A register with 64 bits. Nearly all games only use the lower half: the view shows the other one when the user asks for it.
	public partial class N64Register : ViewModelBase
	{
		public string Label { get; }
		public bool IsReadOnly { get; }

		[ObservableProperty] public partial UInt64 Value { get; set; }
		[ObservableProperty] public partial bool Is64Bit { get; set; }

		//What the view shows
		[ObservableProperty] public partial UInt64 Shown { get; set; }
		[ObservableProperty] public partial string? Max { get; private set; } = "0xFFFFFFFF";

		//The registers of the coprocessor for fractions are also shown as decimal numbers, which can be changed too
		public bool HasNumber { get; }
		[ObservableProperty] public partial string Number { get; set; } = "0";

		private bool _isUpdating = false;

		public N64Register(string name, bool isReadOnly = false, bool hasNumber = false)
		{
			Label = name + ":";
			IsReadOnly = isReadOnly;
			HasNumber = hasNumber;
		}

		private void Update(Action update)
		{
			if(!_isUpdating) {
				_isUpdating = true;
				update();
				_isUpdating = false;
			}
		}

		private void Show()
		{
			Shown = Is64Bit ? Value : (UInt32)Value;
		}

		private void ShowNumber()
		{
			if(HasNumber) {
				Number = Is64Bit ? BitConverter.UInt64BitsToDouble(Value).ToString(CultureInfo.InvariantCulture) : BitConverter.UInt32BitsToSingle((UInt32)Value).ToString(CultureInfo.InvariantCulture);
			}
		}

		partial void OnValueChanged(UInt64 value)
		{
			Update(() => {
				Show();
				ShowNumber();
			});
		}

		partial void OnIs64BitChanged(bool value)
		{
			Update(() => {
				//(The box changes the values that are above its limit)
				if(value) {
					Max = null;
					Show();
				} else {
					Show();
					Max = "0xFFFFFFFF";
				}
				ShowNumber();
			});
		}

		partial void OnShownChanged(UInt64 value)
		{
			Update(() => {
				//32 bits: the processor always fills the other half with the sign. Fractions: it isn't used.
				Value = Is64Bit ? value : (HasNumber ? (Value & 0xFFFFFFFF00000000) | (UInt32)value : (UInt64)(Int64)(Int32)(UInt32)value);
				ShowNumber();
			});
		}

		partial void OnNumberChanged(string value)
		{
			//(The text doesn't change while the user is typing)
			if(!double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out double number)) {
				return;
			}
			Update(() => {
				Value = Is64Bit ? BitConverter.DoubleToUInt64Bits(number) : (Value & 0xFFFFFFFF00000000) | BitConverter.SingleToUInt32Bits((float)number);
				Show();
			});
		}
	}

	//Main processor of the Nintendo 64 (VR4300)
	public partial class N64StatusViewModel : BaseConsoleStatusViewModel
	{
		//Columns of the view. The first register is always 0: its place is used by the program counter.
		public List<N64Register> Registers1 { get; } = CreateRegisters("PC", "AT", "V0", "V1", "A0", "A1", "A2", "A3");
		public List<N64Register> Registers2 { get; } = CreateRegisters("T0", "T1", "T2", "T3", "T4", "T5", "T6", "T7");
		public List<N64Register> Registers3 { get; } = CreateRegisters("S0", "S1", "S2", "S3", "S4", "S5", "S6", "S7");
		public List<N64Register> Registers4 { get; } = CreateRegisters("T8", "T9", "K0", "K1", "GP", "SP", "FP", "RA");
		public List<N64Register> Registers5 { get; } = CreateRegisters("HI", "LO");

		public List<N64Register> FloatRegisters1 { get; } = CreateFloatRegisters(0);
		public List<N64Register> FloatRegisters2 { get; } = CreateFloatRegisters(16);

		//Coprocessor 0, without the registers that are shown above it
		public List<N64Register> SystemRegisters1 { get; }
		public List<N64Register> SystemRegisters2 { get; }
		public List<N64Register> SystemRegisters3 { get; }

		private static readonly (int Index, string Name, bool IsReadOnly)[] _systemRegisters = [
			(0, "INDEX", false),
			(1, "RANDOM", true),
			(6, "WIRED", false),
			(5, "PAGEMASK", false),
			(10, "ENTRYHI", false),
			(2, "ENTRYLO0", false),
			(3, "ENTRYLO1", false),
			(8, "BADVADDR", true),
			(4, "CONTEXT", false),
			(20, "XCONTEXT", false),
			(9, "COUNT", false),
			(11, "COMPARE", false),
			(16, "CONFIG", false),
			(17, "LLADDR", false),
			(18, "WATCHLO", false),
			(19, "WATCHHI", false),
			(28, "TAGLO", false),
			(30, "ERROREPC", false)
		];

		private readonly List<N64Register> _r;
		private readonly List<N64Register> _f;
		private readonly List<N64Register> _system;

		[ObservableProperty] public partial bool Show64Bits { get; set; }
		[ObservableProperty] public partial bool IsDelaySlot { get; set; }
		[ObservableProperty] public partial bool LoadLinked { get; set; }

		[ObservableProperty] public partial UInt32 RegSR { get; set; }
		[ObservableProperty] public partial byte IntMask { get; set; }
		[ObservableProperty] public partial bool FlagIE { get; set; }
		[ObservableProperty] public partial bool FlagEXL { get; set; }
		[ObservableProperty] public partial bool FlagERL { get; set; }
		[ObservableProperty] public partial bool FlagUX { get; set; }
		[ObservableProperty] public partial bool FlagSX { get; set; }
		[ObservableProperty] public partial bool FlagKX { get; set; }
		[ObservableProperty] public partial bool FlagBEV { get; set; }
		[ObservableProperty] public partial bool FlagFR { get; set; }
		[ObservableProperty] public partial bool FlagCU0 { get; set; }
		[ObservableProperty] public partial bool FlagCU1 { get; set; }

		[ObservableProperty] public partial UInt32 RegCAUSE { get; set; }
		[ObservableProperty] public partial UInt32 RegEPC { get; set; }
		[ObservableProperty] public partial string Exception { get; private set; } = "none";

		[ObservableProperty] public partial UInt32 RegFCSR { get; set; }
		[ObservableProperty] public partial bool FlagC { get; set; }

		[ObservableProperty] public partial UInt16 Scanline { get; set; }
		[ObservableProperty] public partial UInt16 Cycle { get; set; }
		[ObservableProperty] public partial string StackPreview { get; private set; } = "";

		//Changes each time that the user changes a register
		[ObservableProperty] public partial int ChangeCount { get; private set; }

		private const UInt32 SrFlags = 0x3440FFE7;
		private const UInt32 ConditionFlag = 0x00800000;
		private const int StackPointer = 29;

		public N64StatusViewModel()
		{
			_r = [.. Registers1, .. Registers2, .. Registers3, .. Registers4];
			_f = [.. FloatRegisters1, .. FloatRegisters2];
			_system = _systemRegisters.Select(register => new N64Register(register.Name, register.IsReadOnly)).ToList();
			SystemRegisters1 = _system[0..6];
			SystemRegisters2 = _system[6..12];
			SystemRegisters3 = _system[12..18];

			N64Register[] registers = [.. _r, .. _f, .. _system, .. Registers5];
			foreach(N64Register register in registers) {
				register.PropertyChanged += (s, e) => {
					if(e.PropertyName == nameof(N64Register.Value)) {
						ChangeCount++;
					}
				};
			}
			this.ObserveProp(nameof(Show64Bits), () => {
				foreach(N64Register register in registers) {
					register.Is64Bit = Show64Bits;
				}
			});

			bool preventUpdate = false;
			this.ObserveProp([nameof(FlagIE), nameof(FlagEXL), nameof(FlagERL), nameof(FlagUX), nameof(FlagSX), nameof(FlagKX), nameof(FlagBEV), nameof(FlagFR), nameof(FlagCU0), nameof(FlagCU1), nameof(IntMask)], () => {
				if(!preventUpdate) {
					RegSR = (RegSR & ~SrFlags) | (FlagIE ? 0x1u : 0) | (FlagEXL ? 0x2u : 0) | (FlagERL ? 0x4u : 0) | (FlagUX ? 0x20u : 0) | (FlagSX ? 0x40u : 0) | (FlagKX ? 0x80u : 0) |
						((UInt32)IntMask << 8) | (FlagBEV ? 0x400000u : 0) | (FlagFR ? 0x4000000u : 0) | (FlagCU0 ? 0x10000000u : 0) | (FlagCU1 ? 0x20000000u : 0);
				}
			});
			this.ObserveProp(nameof(RegSR), () => {
				preventUpdate = true;
				FlagIE = (RegSR & 0x1) != 0;
				FlagEXL = (RegSR & 0x2) != 0;
				FlagERL = (RegSR & 0x4) != 0;
				FlagUX = (RegSR & 0x20) != 0;
				FlagSX = (RegSR & 0x40) != 0;
				FlagKX = (RegSR & 0x80) != 0;
				FlagBEV = (RegSR & 0x400000) != 0;
				FlagFR = (RegSR & 0x4000000) != 0;
				FlagCU0 = (RegSR & 0x10000000) != 0;
				FlagCU1 = (RegSR & 0x20000000) != 0;
				IntMask = (byte)((RegSR >> 8) & 0xFF);
				preventUpdate = false;
			});

			bool preventFcsrUpdate = false;
			this.ObserveProp(nameof(FlagC), () => {
				if(!preventFcsrUpdate) {
					RegFCSR = (RegFCSR & ~ConditionFlag) | (FlagC ? ConditionFlag : 0);
				}
			});
			this.ObserveProp(nameof(RegFCSR), () => {
				preventFcsrUpdate = true;
				FlagC = (RegFCSR & ConditionFlag) != 0;
				preventFcsrUpdate = false;
			});

			this.ObserveProp([nameof(RegCAUSE), nameof(RegEPC)], () => Exception = GetExceptionName(RegCAUSE, RegEPC));
		}

		private static List<N64Register> CreateRegisters(params string[] names)
		{
			return names.Select(name => new N64Register(name)).ToList();
		}

		private static List<N64Register> CreateFloatRegisters(int start)
		{
			return Enumerable.Range(start, 16).Select(i => new N64Register("F" + i, false, true)).ToList();
		}

		private static void Show(List<N64Register> registers, UInt64[] values)
		{
			for(int i = 0; i < registers.Count; i++) {
				registers[i].Value = values[i];
			}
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
				1 => "Virtual memory (write, read-only page)",
				2 => "Virtual memory (read)",
				3 => "Virtual memory (write)",
				4 => "Wrong address (read)",
				5 => "Wrong address (write)",
				6 => "Bus error (instruction)",
				7 => "Bus error (data)",
				8 => "SYSCALL",
				9 => "BREAK",
				10 => "Unknown instruction",
				11 => "Coprocessor not usable",
				12 => "Overflow",
				13 => "Trap",
				15 => "Floating point",
				23 => "Watch",
				_ => "$" + code.ToString("X2")
			};
			return (cause & 0x80000000) != 0 ? name + ", in a delay slot" : name;
		}

		//The values at the stack pointer, until the end of the work RAM
		private static string GetStackPreview(UInt32 stackPointer)
		{
			UInt32 start = N64MemoryMap.GetPosition(stackPointer) & 0xFFFFFFFC;
			if(start >= N64MemoryMap.RspPosition) {
				return "";
			}

			byte[] values = DebugApi.GetMemoryValues(MemoryType.N64Memory, start, Math.Min(N64MemoryMap.RspPosition, start + 30 * 4) - 1);
			StringBuilder sb = new StringBuilder();
			for(int i = 0; i + 3 < values.Length; i += 4) {
				sb.Append($"${BinaryPrimitives.ReadUInt32BigEndian(values.AsSpan(i)):X8} ");
			}
			return sb.ToString();
		}

		protected override void InternalUpdateUiState()
		{
			N64CpuState cpu = DebugApi.GetCpuState<N64CpuState>(CpuType.N64);
			UpdateCycleCount(cpu.CycleCount);
			Show(_r, [cpu.PC, .. cpu.R[1..]]);
			Show(Registers5, [cpu.HI, cpu.LO]);
			Show(_f, cpu.F);
			Show(_system, _systemRegisters.Select(register => cpu.Cop0[register.Index]).ToArray());
			RegSR = (UInt32)cpu.Cop0[12];
			RegCAUSE = (UInt32)cpu.Cop0[13];
			RegEPC = (UInt32)cpu.Cop0[14];
			RegFCSR = cpu.FpuControl;
			IsDelaySlot = cpu.IsDelaySlot;
			LoadLinked = cpu.LoadLinked;

			N64PpuState ppu = DebugApi.GetPpuState<N64PpuState>(CpuType.N64);
			Scanline = (UInt16)ppu.Scanline;
			Cycle = (UInt16)ppu.Cycle;

			StackPreview = GetStackPreview((UInt32)cpu.R[StackPointer]);
		}

		protected override void InternalUpdateConsoleState()
		{
			N64CpuState cpu = DebugApi.GetCpuState<N64CpuState>(CpuType.N64);
			cpu.PC = _r[0].Value;
			cpu.R = [0, .. _r.Skip(1).Select(register => register.Value)];
			cpu.HI = Registers5[0].Value;
			cpu.LO = Registers5[1].Value;
			cpu.F = _f.Select(register => register.Value).ToArray();
			cpu.FpuControl = RegFCSR;
			for(int i = 0; i < _systemRegisters.Length; i++) {
				cpu.Cop0[_systemRegisters[i].Index] = _system[i].Value;
			}
			cpu.Cop0[12] = RegSR;
			cpu.Cop0[13] = RegCAUSE;
			if(RegEPC != (UInt32)cpu.Cop0[14]) {
				cpu.Cop0[14] = (UInt64)(Int64)(Int32)RegEPC;
			}
			DebugApi.SetCpuState(cpu, CpuType.N64);
		}
	}
}
