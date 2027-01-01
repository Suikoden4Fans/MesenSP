//Checks the registers of the Nintendo 64 in the debugger's window: what the boxes show, and what the console gets when the user types
using Avalonia.Threading;
using Mesen.Controls;
using Mesen.Debugger.StatusViews;
using Mesen.Interop;
using System;
using System.Collections.Generic;
using System.Linq;

int checks = 0;
int errors = 0;

void Check(string name, object? value, object? expected)
{
	checks++;
	if(!Equals(value, expected) && ++errors <= 20) {
		Console.WriteLine($"ERROR {name}: {value ?? "null"}, expected {expected ?? "null"}");
	}
}

//Like the bindings of N64StatusView.axaml
MesenNumericTextBox Bind(N64Register register)
{
	MesenNumericTextBox box = new() { Hex = true };
	bool isUpdating = false;
	void Update()
	{
		if(!isUpdating) {
			isUpdating = true;
			box.Value = register.Shown;
			isUpdating = false;
		}
	}
	register.PropertyChanged += (s, e) => {
		if(e.PropertyName == nameof(N64Register.Shown)) {
			Update();
		} else if(e.PropertyName == nameof(N64Register.Max)) {
			box.Max = register.Max;
		}
	};
	box.PropertyChanged += property => {
		if(property == MesenNumericTextBox.ValueProperty && !isUpdating) {
			isUpdating = true;
			register.Shown = Convert.ToUInt64(box.Value);
			isUpdating = false;
		}
	};
	Update();
	box.Max = register.Max;
	box.Initialize();
	return box;
}

Random random = new(64);
N64CpuState CreateState()
{
	UInt64 Address() => 0xFFFFFFFF80000000 | (UInt32)random.Next();
	return new() {
		CycleCount = (UInt64)random.Next(),
		R = [0, .. Enumerable.Range(1, 31).Select(i => i % 3 == 0 ? (UInt64)random.NextInt64() : Address())],
		HI = Address(),
		LO = (UInt64)random.NextInt64(),
		PC = Address(),
		Cop0 = Enumerable.Range(0, 32).Select(i => Address()).ToArray(),
		F = Enumerable.Range(0, 32).Select(i => BitConverter.DoubleToUInt64Bits(random.NextDouble() * 1000 - 500)).ToArray(),
		FpuControl = (UInt32)random.Next() & 0x0183FFFF
	};
}

string GetText(N64CpuState state)
{
	return string.Join(" ", state.R.Concat([state.HI, state.LO, state.PC]).Concat(state.Cop0).Concat(state.F).Select(value => value.ToString("X16"))) + " " + state.FpuControl.ToString("X8");
}

//Main processor
DebugApi.Cpu = CreateState();
N64StatusViewModel view = new();
view.UpdateUiState();
List<N64Register> registers = [.. view.Registers1, .. view.Registers2, .. view.Registers3, .. view.Registers4, .. view.Registers5, .. view.FloatRegisters1, .. view.FloatRegisters2];
List<MesenNumericTextBox> boxes = registers.Select(Bind).ToList();

void CheckBoxes(string name)
{
	Dispatcher.UIThread.Run();
	UInt64[] values = [DebugApi.Cpu.PC, .. DebugApi.Cpu.R[1..], DebugApi.Cpu.HI, DebugApi.Cpu.LO, .. DebugApi.Cpu.F];
	for(int i = 0; i < boxes.Count; i++) {
		string expected = view.Show64Bits ? values[i].ToString("X16") : ((UInt32)values[i]).ToString("X8");
		Check($"{name}, {registers[i].Label} text", boxes[i].Text, expected);
		Check($"{name}, {registers[i].Label} value", registers[i].Value, values[i]);
	}
}

//The console stops again and again, with other values, while one of the boxes has the focus
foreach(bool is64Bit in new[] { false, true, false }) {
	view.Show64Bits = is64Bit;
	CheckBoxes("other number of bits");
	for(int i = 0; i < 20; i++) {
		boxes[i].Focus();
		DebugApi.Cpu = CreateState();
		view.UpdateUiState();
		CheckBoxes("new values");
		boxes[i].LeaveFocus();
		CheckBoxes("without the focus");

		//The user hasn't changed anything
		string before = GetText(DebugApi.Cpu);
		view.UpdateConsoleState();
		Check("nothing changed", GetText(DebugApi.Cpu), before);
	}
}

//Typing
void Type(MesenNumericTextBox box, string text)
{
	box.Focus();
	box.Type(text);
	box.LeaveFocus();
	Dispatcher.UIThread.Run();
	view.UpdateConsoleState();
}

MesenNumericTextBox GetBox(string name) => boxes[registers.FindIndex(register => register.Label == name + ":")];

Type(GetBox("V0"), "12345678");
Check("V0", DebugApi.Cpu.R[2], 0x12345678ul);
Type(GetBox("RA"), "80001234");
Check("RA, 32 bits: the other half is the sign", DebugApi.Cpu.R[31], 0xFFFFFFFF80001234);
Type(GetBox("PC"), "80000400");
Check("PC", DebugApi.Cpu.PC, 0xFFFFFFFF80000400);
Type(GetBox("LO"), "7");
Check("LO", DebugApi.Cpu.LO, 7ul);
UInt64 fraction = DebugApi.Cpu.F[4];
Type(GetBox("F4"), "3FC00000");
Check("F4, 32 bits: the other half stays", DebugApi.Cpu.F[4], (fraction & 0xFFFFFFFF00000000) | 0x3FC00000);
Check("F4 as a number", registers.First(register => register.Label == "F4:").Number, "1.5");
registers.First(register => register.Label == "F31:").Number = "-2.25";
view.UpdateConsoleState();
Check("F31, typed as a number", (UInt32)DebugApi.Cpu.F[31], 0xC0100000u);

view.Show64Bits = true;
Type(GetBox("S0"), "FEDCBA9876543210");
Check("S0, 64 bits", DebugApi.Cpu.R[16], 0xFEDCBA9876543210);
Type(GetBox("F4"), "4004000000000000");
Check("F4, 64 bits, as a number", registers.First(register => register.Label == "F4:").Number, "2.5");
registers.First(register => register.Label == "F5:").Number = "1e300";
view.UpdateConsoleState();
Check("F5, 64 bits, typed as a number", DebugApi.Cpu.F[5], BitConverter.DoubleToUInt64Bits(1e300));
view.Show64Bits = false;
Check("other registers", DebugApi.Cpu.R[2], 0x12345678ul);

//Flags of the status register
DebugApi.Cpu.Cop0[12] = 0x34000401;
view.UpdateUiState();
Check("flags", (view.FlagIE, view.FlagEXL, view.FlagFR, view.FlagCU0, view.FlagCU1, view.IntMask), (true, false, true, true, true, (byte)4));
view.FlagIE = false;
view.IntMask = 0xFF;
view.UpdateConsoleState();
Check("SR", (UInt32)DebugApi.Cpu.Cop0[12], 0x3400FF00u);

//RSP
DebugApi.Rsp = new() { R = new UInt32[32], V = Enumerable.Range(0, 256).Select(i => (UInt16)(i * 257)).ToArray(), Accumulator = new UInt16[24], PC = 0x1040 };
N64RspStatusViewModel rspView = new();
rspView.UpdateUiState();
Check("V01", rspView.Vectors[1].Text, "0808 0909 0A0A 0B0B 0C0C 0D0D 0E0E 0F0F");
int changeCount = DebugApi.ChangeCount;
rspView.UpdateConsoleState();
Check("RSP, nothing changed", DebugApi.ChangeCount, changeCount);
rspView.Vectors[1].Text = "1 2 3 4 5 6 7";
rspView.UpdateConsoleState();
Check("V01, not complete", DebugApi.Rsp.V[8], (UInt16)0x0808);
rspView.Vectors[1].Text = "1 2 3 4 5 6 7 fffF";
rspView.Registers4[7].Value = 0x1234;
rspView.UpdateConsoleState();
Check("V01, changed", string.Join(" ", DebugApi.Rsp.V[8..16]), "1 2 3 4 5 6 7 65535");
Check("V02, not changed", DebugApi.Rsp.V[16], (UInt16)0x1010);
Check("RA of the RSP", DebugApi.Rsp.R[31], 0x1234u);

Console.WriteLine($"{checks - errors}/{checks} checks of the registers passed");
return errors == 0 ? 0 : 1;
