using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace Mesen.Debugger.StatusViews
{
	public partial class N64RspRegister : ViewModelBase
	{
		public string Label { get; }
		[ObservableProperty] public partial UInt32 Value { get; set; }

		public N64RspRegister(string name)
		{
			Label = name + ":";
		}
	}

	//8 numbers with 16 bits. The user can change the text: 8 hexadecimal numbers.
	public partial class N64RspVector : ViewModelBase
	{
		public string Label { get; }
		public UInt16[] Values { get; private set; } = new UInt16[8];
		[ObservableProperty] public partial string Text { get; set; } = "";

		public N64RspVector(string name)
		{
			Label = name + ":";
			Show(Values);
		}

		public void Show(UInt16[] values)
		{
			Values = values;
			Text = string.Join(" ", values.Select(value => value.ToString("X4")));
		}

		partial void OnTextChanged(string value)
		{
			string[] parts = value.Split(' ', StringSplitOptions.RemoveEmptyEntries);
			UInt16[] values = new UInt16[8];
			if(parts.Length == 8) {
				for(int i = 0; i < 8; i++) {
					if(!UInt16.TryParse(parts[i], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out values[i])) {
						return;
					}
				}
				Values = values;
			}
		}
	}

	//Second processor of the Nintendo 64 (RSP): its programs prepare the graphics and the sound, with calculations for 8 numbers at once
	public partial class N64RspStatusViewModel : BaseConsoleStatusViewModel
	{
		//Columns of the view. The first register is always 0: its place is used by the program counter.
		public List<N64RspRegister> Registers1 { get; } = CreateRegisters("PC", "AT", "V0", "V1", "A0", "A1", "A2", "A3");
		public List<N64RspRegister> Registers2 { get; } = CreateRegisters("T0", "T1", "T2", "T3", "T4", "T5", "T6", "T7");
		public List<N64RspRegister> Registers3 { get; } = CreateRegisters("S0", "S1", "S2", "S3", "S4", "S5", "S6", "S7");
		public List<N64RspRegister> Registers4 { get; } = CreateRegisters("T8", "T9", "K0", "K1", "GP", "SP", "FP", "RA");

		public List<N64RspVector> Vectors { get; } = Enumerable.Range(0, 32).Select(i => new N64RspVector("V" + i.ToString("00"))).ToList();
		public List<N64RspVector> Accumulator { get; } = [new("ACC_HI"), new("ACC_MD"), new("ACC_LO")];

		private readonly List<N64RspRegister> _r;

		[ObservableProperty] public partial UInt16 RegVCO { get; set; }
		[ObservableProperty] public partial UInt16 RegVCC { get; set; }
		[ObservableProperty] public partial byte RegVCE { get; set; }

		[ObservableProperty] public partial UInt32 RegStatus { get; set; }
		[ObservableProperty] public partial UInt32 DmaMemoryAddress { get; set; }
		[ObservableProperty] public partial UInt32 DmaRamAddress { get; set; }
		[ObservableProperty] public partial bool IsHalted { get; set; }
		[ObservableProperty] public partial bool IsDelaySlot { get; set; }

		[ObservableProperty] public partial UInt16 Scanline { get; set; }
		[ObservableProperty] public partial UInt16 Cycle { get; set; }

		//Changes each time that the user changes a register
		[ObservableProperty] public partial int ChangeCount { get; private set; }

		public N64RspStatusViewModel()
		{
			_r = [.. Registers1, .. Registers2, .. Registers3, .. Registers4];
			foreach(ViewModelBase register in _r.Concat<ViewModelBase>(Vectors).Concat(Accumulator)) {
				register.PropertyChanged += (s, e) => ChangeCount++;
			}
		}

		private static List<N64RspRegister> CreateRegisters(params string[] names)
		{
			return names.Select(name => new N64RspRegister(name)).ToList();
		}

		private static void Show(List<N64RspVector> vectors, UInt16[] values)
		{
			for(int i = 0; i < vectors.Count; i++) {
				vectors[i].Show(values[(i * 8)..((i + 1) * 8)]);
			}
		}

		protected override void InternalUpdateUiState()
		{
			N64RspState rsp = DebugApi.GetCpuState<N64RspState>(CpuType.N64Rsp);
			UpdateCycleCount(rsp.CycleCount);
			_r[0].Value = rsp.PC;
			for(int i = 1; i < 32; i++) {
				_r[i].Value = rsp.R[i];
			}
			Show(Vectors, rsp.V);
			Show(Accumulator, rsp.Accumulator);
			RegVCO = rsp.VCO;
			RegVCC = rsp.VCC;
			RegVCE = rsp.VCE;
			RegStatus = rsp.Status;
			DmaMemoryAddress = rsp.DmaMemoryAddress;
			DmaRamAddress = rsp.DmaRamAddress;
			IsHalted = rsp.Halted;
			IsDelaySlot = rsp.IsDelaySlot;

			N64PpuState ppu = DebugApi.GetPpuState<N64PpuState>(CpuType.N64Rsp);
			Scanline = (UInt16)ppu.Scanline;
			Cycle = (UInt16)ppu.Cycle;
		}

		protected override void InternalUpdateConsoleState()
		{
			N64RspState rsp = DebugApi.GetCpuState<N64RspState>(CpuType.N64Rsp);
			rsp.PC = _r[0].Value;
			rsp.R = [0, .. _r.Skip(1).Select(register => register.Value)];
			rsp.V = Vectors.SelectMany(vector => vector.Values).ToArray();
			rsp.Accumulator = Accumulator.SelectMany(vector => vector.Values).ToArray();
			rsp.VCO = RegVCO;
			rsp.VCC = RegVCC;
			rsp.VCE = RegVCE;
			DebugApi.SetCpuState(rsp, CpuType.N64Rsp);
		}
	}
}
