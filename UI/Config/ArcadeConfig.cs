using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using System;
using System.Runtime.InteropServices;

namespace Mesen.Config;

public partial class ArcadeConfig : BaseConfig<ArcadeConfig>
{
	//The screens of the machines are 4:3 (or 3:4), but the picture has 384 x 224 pixels: it's too wide without this
	[ObservableProperty] public partial ConsoleOverrideConfig ConfigOverrides { get; set; } = new() { OverrideAspectRatio = true, AspectRatio = VideoAspectRatio.Auto };

	[ObservableProperty] public partial ArcadeControllerConfig Port1 { get; set; } = new();
	[ObservableProperty] public partial ArcadeControllerConfig Port2 { get; set; } = new();
	[ObservableProperty] public partial ArcadeControllerConfig Port3 { get; set; } = new();
	[ObservableProperty] public partial ArcadeControllerConfig Port4 { get; set; } = new();
	[ObservableProperty] public partial ArcadeControllerConfig Switches { get; set; } = new();

	[ObservableProperty] public partial bool AutoRotate { get; set; } = true;
	[ObservableProperty] public partial bool BlendFrames { get; set; } = false;
	[ObservableProperty] public partial RamState RamPowerOnState { get; set; } = RamState.AllZeros;

	[ObservableProperty][MinMax(0, 100)] public partial UInt32 MusicVolume { get; set; } = 100;
	[ObservableProperty][MinMax(0, 100)] public partial UInt32 SampleVolume { get; set; } = 100;
	[ObservableProperty][MinMax(0, 100)] public partial UInt32 QSoundVolume { get; set; } = 100;

	public void ApplyConfig()
	{
		Switches.Type = ControllerType.ArcadeSwitches;

		ConfigApi.SetArcadeConfig(new InteropArcadeConfig() {
			Port1 = Port1.ToInterop(),
			Port2 = Port2.ToInterop(),
			Port3 = Port3.ToInterop(),
			Port4 = Port4.ToInterop(),
			Switches = Switches.ToInterop(),

			AutoRotate = AutoRotate,
			BlendFrames = BlendFrames,
			RamPowerOnState = RamPowerOnState,

			MusicVolume = MusicVolume,
			SampleVolume = SampleVolume,
			QSoundVolume = QSoundVolume,
		});
	}

	internal void InitializeDefaults(DefaultKeyMappingType defaultMappings)
	{
		Port1.InitDefaults<ArcadeKeyMapping>(defaultMappings, ControllerType.ArcadeController);

		//Without keys, but the games show that the other players are there
		Port2.Type = ControllerType.ArcadeController;
		Port3.Type = ControllerType.ArcadeController;
		Port4.Type = ControllerType.ArcadeController;

		Switches.Type = ControllerType.ArcadeSwitches;
		Switches.Mapping1.SetDefaultKeys(ControllerType.ArcadeSwitches, null);
	}
}

//Mirrors ArcadeConfig in Core/Shared/SettingTypes.h
[StructLayout(LayoutKind.Sequential)]
public struct InteropArcadeConfig
{
	public InteropControllerConfig Port1;
	public InteropControllerConfig Port2;
	public InteropControllerConfig Port3;
	public InteropControllerConfig Port4;
	public InteropControllerConfig Switches;

	[MarshalAs(UnmanagedType.I1)] public bool AutoRotate;
	[MarshalAs(UnmanagedType.I1)] public bool BlendFrames;
	public RamState RamPowerOnState;

	public UInt32 MusicVolume;
	public UInt32 SampleVolume;
	public UInt32 QSoundVolume;
}
