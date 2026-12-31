using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using System.Runtime.InteropServices;

namespace Mesen.Config;

public partial class PsxConfig : BaseConfig<PsxConfig>
{
	[ObservableProperty] public partial ConsoleOverrideConfig ConfigOverrides { get; set; } = new();

	[ObservableProperty] public partial PsxControllerConfig Port1 { get; set; } = new();
	[ObservableProperty] public partial PsxControllerConfig Port2 { get; set; } = new();

	[ObservableProperty] public partial PsxRegion Region { get; set; } = PsxRegion.Auto;
	[ObservableProperty] public partial PsxBios Bios { get; set; } = PsxBios.Auto;
	[ObservableProperty] public partial PsxDeinterlaceMode DeinterlaceMode { get; set; } = PsxDeinterlaceMode.Blend;

	[ObservableProperty] public partial bool SkipIntro { get; set; } = false;
	[ObservableProperty] public partial bool MemoryCard1 { get; set; } = true;
	[ObservableProperty] public partial bool MemoryCard2 { get; set; } = true;
	[ObservableProperty] public partial bool Vibration { get; set; } = true;
	[ObservableProperty] public partial bool BlendFrames { get; set; } = false;

	public void ApplyConfig()
	{
		ConfigApi.SetPsxConfig(new InteropPsxConfig() {
			Port1 = Port1.ToInterop(),
			Port2 = Port2.ToInterop(),

			Region = Region,
			Bios = Bios,
			DeinterlaceMode = DeinterlaceMode,

			SkipIntro = SkipIntro,
			MemoryCard1 = MemoryCard1,
			MemoryCard2 = MemoryCard2,
			Vibration = Vibration,
			BlendFrames = BlendFrames,
		});
	}

	internal void InitializeDefaults(DefaultKeyMappingType defaultMappings)
	{
		Port1.InitDefaults<PsxKeyMapping>(defaultMappings, ControllerType.PsxDualShock);
	}
}

//Mirrors PsxConfig in Core/Shared/SettingTypes.h
[StructLayout(LayoutKind.Sequential)]
public struct InteropPsxConfig
{
	public InteropControllerConfig Port1;
	public InteropControllerConfig Port2;

	public PsxRegion Region;
	public PsxBios Bios;
	public PsxDeinterlaceMode DeinterlaceMode;

	[MarshalAs(UnmanagedType.I1)] public bool SkipIntro;
	[MarshalAs(UnmanagedType.I1)] public bool MemoryCard1;
	[MarshalAs(UnmanagedType.I1)] public bool MemoryCard2;
	[MarshalAs(UnmanagedType.I1)] public bool Vibration;
	[MarshalAs(UnmanagedType.I1)] public bool BlendFrames;
}

public enum PsxRegion
{
	Auto = 0,
	Japan = 1,
	NorthAmerica = 2,
	Europe = 3
}

public enum PsxBios
{
	Auto = 0,
	BuiltIn = 1,
	Console = 2
}

public enum PsxDeinterlaceMode
{
	Weave = 0,
	Bob = 1,
	Blend = 2
}
