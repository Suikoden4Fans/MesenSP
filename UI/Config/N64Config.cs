using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using System.Runtime.InteropServices;

namespace Mesen.Config;

public partial class N64Config : BaseConfig<N64Config>
{
	[ObservableProperty] public partial ConsoleOverrideConfig ConfigOverrides { get; set; } = new();

	[ObservableProperty] public partial N64ControllerConfig Port1 { get; set; } = new();
	[ObservableProperty] public partial N64ControllerConfig Port2 { get; set; } = new();
	[ObservableProperty] public partial N64ControllerConfig Port3 { get; set; } = new();
	[ObservableProperty] public partial N64ControllerConfig Port4 { get; set; } = new();

	[ObservableProperty] public partial N64Accessory Accessory1 { get; set; } = N64Accessory.Auto;
	[ObservableProperty] public partial N64Accessory Accessory2 { get; set; } = N64Accessory.Auto;
	[ObservableProperty] public partial N64Accessory Accessory3 { get; set; } = N64Accessory.Auto;
	[ObservableProperty] public partial N64Accessory Accessory4 { get; set; } = N64Accessory.Auto;

	[ObservableProperty] public partial N64Region Region { get; set; } = N64Region.Auto;
	[ObservableProperty] public partial N64SaveType SaveType { get; set; } = N64SaveType.Auto;
	[ObservableProperty] public partial N64Resolution Resolution { get; set; } = N64Resolution.Native;
	[ObservableProperty] public partial N64DeinterlaceMode DeinterlaceMode { get; set; } = N64DeinterlaceMode.Bob;

	[ObservableProperty] public partial bool Supersampling { get; set; } = false;
	[ObservableProperty] public partial bool VideoFilters { get; set; } = true;
	[ObservableProperty] public partial bool ExpansionPak { get; set; } = true;
	[ObservableProperty] public partial bool Vibration { get; set; } = true;
	[ObservableProperty] public partial bool BlendFrames { get; set; } = false;

	public void ApplyConfig()
	{
		ConfigApi.SetN64Config(new InteropN64Config() {
			Port1 = Port1.ToInterop(),
			Port2 = Port2.ToInterop(),
			Port3 = Port3.ToInterop(),
			Port4 = Port4.ToInterop(),

			Accessory1 = Accessory1,
			Accessory2 = Accessory2,
			Accessory3 = Accessory3,
			Accessory4 = Accessory4,

			Region = Region,
			SaveType = SaveType,
			Resolution = Resolution,
			DeinterlaceMode = DeinterlaceMode,

			Supersampling = Supersampling,
			VideoFilters = VideoFilters,
			ExpansionPak = ExpansionPak,
			Vibration = Vibration,
			BlendFrames = BlendFrames,
		});
	}

	internal void InitializeDefaults(DefaultKeyMappingType defaultMappings)
	{
		Port1.InitDefaults<N64KeyMapping>(defaultMappings, ControllerType.N64Controller);
	}
}

//Mirrors N64Config in Core/Shared/SettingTypes.h
[StructLayout(LayoutKind.Sequential)]
public struct InteropN64Config
{
	public InteropControllerConfig Port1;
	public InteropControllerConfig Port2;
	public InteropControllerConfig Port3;
	public InteropControllerConfig Port4;

	public N64Accessory Accessory1;
	public N64Accessory Accessory2;
	public N64Accessory Accessory3;
	public N64Accessory Accessory4;

	public N64Region Region;
	public N64SaveType SaveType;
	public N64Resolution Resolution;
	public N64DeinterlaceMode DeinterlaceMode;

	[MarshalAs(UnmanagedType.I1)] public bool Supersampling;
	[MarshalAs(UnmanagedType.I1)] public bool VideoFilters;
	[MarshalAs(UnmanagedType.I1)] public bool ExpansionPak;
	[MarshalAs(UnmanagedType.I1)] public bool Vibration;
	[MarshalAs(UnmanagedType.I1)] public bool BlendFrames;
}

public enum N64Accessory
{
	Auto = 0,
	None = 1,
	ControllerPak = 2,
	RumblePak = 3
}

public enum N64Region
{
	Auto = 0,
	Ntsc = 1,
	Pal = 2
}

public enum N64SaveType
{
	Auto = 0,
	None = 1,
	Eeprom4K = 2,
	Eeprom16K = 3,
	Sram = 4,
	Sram96K = 5,
	Sram128K = 6,
	FlashRam = 7
}

public enum N64Resolution
{
	Native = 1,
	X2 = 2,
	X4 = 4,
	X8 = 8
}

public enum N64DeinterlaceMode
{
	Bob = 0,
	Weave = 1
}
