using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;

namespace Mesen.Debugger.StatusViews
{
	//A register of the SH-4. The floating point registers are also shown as decimal numbers, which can be changed too.
	public partial class Sh4Register : ViewModelBase
	{
		public string Label { get; }
		[ObservableProperty] public partial UInt32 Value { get; set; }
		[ObservableProperty] public partial string Number { get; set; } = "0";

		private bool _isUpdating = false;

		public Sh4Register(string name)
		{
			Label = name + ":";
		}

		partial void OnValueChanged(UInt32 value)
		{
			if(!_isUpdating) {
				_isUpdating = true;
				Number = BitConverter.UInt32BitsToSingle(value).ToString(CultureInfo.InvariantCulture);
				_isUpdating = false;
			}
		}

		partial void OnNumberChanged(string value)
		{
			//(The text doesn't change while the user is typing)
			if(!_isUpdating && float.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out float number)) {
				_isUpdating = true;
				Value = BitConverter.SingleToUInt32Bits(number);
				_isUpdating = false;
			}
		}
	}

	//Main processor of the Dreamcast (SH-4). R15 is the stack pointer.
	public partial class Sh4StatusViewModel : BaseConsoleStatusViewModel
	{
		//Columns of the view
		public List<Sh4Register> Registers1 { get; } = CreateRegisters("R", 0, 8);
		public List<Sh4Register> Registers2 { get; } = CreateRegisters("R", 8, 8);
		public List<Sh4Register> Registers3 { get; } = CreateRegisters("PC", "PR", "GBR", "VBR", "MACH", "MACL", "SSR", "SPC");
		public List<Sh4Register> Registers4 { get; } = CreateRegisters("SGR", "DBR", "FPUL");
		public List<Sh4Register> BankRegisters1 { get; } = CreateRegisters("R", 0, 4);
		public List<Sh4Register> BankRegisters2 { get; } = CreateRegisters("R", 4, 4);
		public List<Sh4Register> FloatRegisters1 { get; } = CreateRegisters("FR", 0, 8);
		public List<Sh4Register> FloatRegisters2 { get; } = CreateRegisters("FR", 8, 8);
		public List<Sh4Register> FloatBankRegisters1 { get; } = CreateRegisters("XF", 0, 8);
		public List<Sh4Register> FloatBankRegisters2 { get; } = CreateRegisters("XF", 8, 8);

		private readonly List<Sh4Register> _r;
		private readonly List<Sh4Register> _bank;
		private readonly List<Sh4Register> _fr;
		private readonly List<Sh4Register> _xf;

		[ObservableProperty] public partial UInt32 RegSR { get; set; }
		[ObservableProperty] public partial byte IntMask { get; set; }
		[ObservableProperty] public partial bool FlagT { get; set; }
		[ObservableProperty] public partial bool FlagS { get; set; }
		[ObservableProperty] public partial bool FlagQ { get; set; }
		[ObservableProperty] public partial bool FlagM { get; set; }
		[ObservableProperty] public partial bool FlagFD { get; set; }
		[ObservableProperty] public partial bool FlagBL { get; set; }
		[ObservableProperty] public partial bool FlagRB { get; set; }
		[ObservableProperty] public partial bool FlagMD { get; set; }

		[ObservableProperty] public partial UInt32 RegFPSCR { get; set; }
		[ObservableProperty] public partial bool FlagDN { get; set; }
		[ObservableProperty] public partial bool FlagPR { get; set; }
		[ObservableProperty] public partial bool FlagSZ { get; set; }
		[ObservableProperty] public partial bool FlagFR { get; set; }

		[ObservableProperty] public partial UInt16 Scanline { get; set; }
		[ObservableProperty] public partial UInt16 Cycle { get; set; }
		[ObservableProperty] public partial string StackPreview { get; private set; } = "";

		//Changes each time that the user changes a register
		[ObservableProperty] public partial int ChangeCount { get; private set; }

		private const UInt32 SrFlags = 0x700083F3;
		private const UInt32 FpscrFlags = 0x003C0000;

		public Sh4StatusViewModel()
		{
			_r = [.. Registers1, .. Registers2];
			_bank = [.. BankRegisters1, .. BankRegisters2];
			_fr = [.. FloatRegisters1, .. FloatRegisters2];
			_xf = [.. FloatBankRegisters1, .. FloatBankRegisters2];

			foreach(Sh4Register register in _r.Concat(_bank).Concat(_fr).Concat(_xf).Concat(Registers3).Concat(Registers4)) {
				register.PropertyChanged += (s, e) => ChangeCount++;
			}

			bool preventUpdate = false;
			this.ObserveProp([nameof(FlagT), nameof(FlagS), nameof(FlagQ), nameof(FlagM), nameof(FlagFD), nameof(FlagBL), nameof(FlagRB), nameof(FlagMD), nameof(IntMask)], () => {
				if(!preventUpdate) {
					RegSR = (UInt32)((FlagT ? 0x1 : 0) | (FlagS ? 0x2 : 0) | ((IntMask & 0xF) << 4) | (FlagQ ? 0x100 : 0) | (FlagM ? 0x200 : 0) |
						(FlagFD ? 0x8000 : 0) | (FlagBL ? 0x10000000 : 0) | (FlagRB ? 0x20000000 : 0) | (FlagMD ? 0x40000000 : 0));
				}
			});
			this.ObserveProp(nameof(RegSR), () => {
				preventUpdate = true;
				FlagT = (RegSR & 0x1) != 0;
				FlagS = (RegSR & 0x2) != 0;
				FlagQ = (RegSR & 0x100) != 0;
				FlagM = (RegSR & 0x200) != 0;
				FlagFD = (RegSR & 0x8000) != 0;
				FlagBL = (RegSR & 0x10000000) != 0;
				FlagRB = (RegSR & 0x20000000) != 0;
				FlagMD = (RegSR & 0x40000000) != 0;
				IntMask = (byte)((RegSR >> 4) & 0xF);
				preventUpdate = false;
			});

			bool preventFpscrUpdate = false;
			this.ObserveProp([nameof(FlagDN), nameof(FlagPR), nameof(FlagSZ), nameof(FlagFR)], () => {
				if(!preventFpscrUpdate) {
					RegFPSCR = (RegFPSCR & ~FpscrFlags) | (FlagDN ? 0x40000u : 0) | (FlagPR ? 0x80000u : 0) | (FlagSZ ? 0x100000u : 0) | (FlagFR ? 0x200000u : 0);
				}
			});
			this.ObserveProp(nameof(RegFPSCR), () => {
				preventFpscrUpdate = true;
				FlagDN = (RegFPSCR & 0x40000) != 0;
				FlagPR = (RegFPSCR & 0x80000) != 0;
				FlagSZ = (RegFPSCR & 0x100000) != 0;
				FlagFR = (RegFPSCR & 0x200000) != 0;
				preventFpscrUpdate = false;
			});
		}

		private static List<Sh4Register> CreateRegisters(string prefix, int first, int count)
		{
			return Enumerable.Range(first, count).Select(i => new Sh4Register(prefix + i)).ToList();
		}

		private static List<Sh4Register> CreateRegisters(params string[] names)
		{
			return names.Select(name => new Sh4Register(name)).ToList();
		}

		private static void Show(List<Sh4Register> registers, UInt32[] values)
		{
			for(int i = 0; i < registers.Count; i++) {
				registers[i].Value = values[i];
			}
		}

		private static UInt32[] GetValues(List<Sh4Register> registers)
		{
			return registers.Select(register => register.Value).ToArray();
		}

		protected override void InternalUpdateUiState()
		{
			DreamcastSh4State cpu = DebugApi.GetCpuState<DreamcastSh4State>(CpuType.DreamcastSh4);
			UpdateCycleCount(cpu.CycleCount);
			Show(_r, cpu.R);
			Show(_bank, cpu.Bank);
			Show(_fr, cpu.FR);
			Show(_xf, cpu.XF);
			Show(Registers3, [cpu.PC, cpu.PR, cpu.GBR, cpu.VBR, cpu.MACH, cpu.MACL, cpu.SSR, cpu.SPC]);
			Show(Registers4, [cpu.SGR, cpu.DBR, cpu.FPUL]);
			RegSR = cpu.SR & SrFlags;
			RegFPSCR = cpu.FPSCR;

			DreamcastPpuState ppu = DebugApi.GetPpuState<DreamcastPpuState>(CpuType.DreamcastSh4);
			Scanline = (UInt16)ppu.Scanline;
			Cycle = (UInt16)ppu.Cycle;

			//(The 3 upper bits of the address only select how the memory is used)
			UInt32 stackPointer = cpu.R[15] & 0x1FFFFFFC;
			byte[] stackValues = DebugApi.GetMemoryValues(MemoryType.DreamcastSh4Memory, stackPointer, stackPointer + 30 * 4 - 1);
			StringBuilder sb = new StringBuilder();
			for(int i = 0; i + 3 < stackValues.Length; i += 4) {
				sb.Append($"${BitConverter.ToUInt32(stackValues, i):X8} ");
			}
			StackPreview = sb.ToString();
		}

		protected override void InternalUpdateConsoleState()
		{
			DreamcastSh4State cpu = DebugApi.GetCpuState<DreamcastSh4State>(CpuType.DreamcastSh4);
			cpu.R = GetValues(_r);
			cpu.Bank = GetValues(_bank);
			cpu.FR = GetValues(_fr);
			cpu.XF = GetValues(_xf);
			cpu.PC = Registers3[0].Value;
			cpu.PR = Registers3[1].Value;
			cpu.GBR = Registers3[2].Value;
			cpu.VBR = Registers3[3].Value;
			cpu.MACH = Registers3[4].Value;
			cpu.MACL = Registers3[5].Value;
			cpu.SSR = Registers3[6].Value;
			cpu.SPC = Registers3[7].Value;
			cpu.SGR = Registers4[0].Value;
			cpu.DBR = Registers4[1].Value;
			cpu.FPUL = Registers4[2].Value;
			cpu.SR = (cpu.SR & ~SrFlags) | (RegSR & SrFlags);
			cpu.FPSCR = RegFPSCR;
			DebugApi.SetCpuState(cpu, CpuType.DreamcastSh4);
		}
	}
}
