using Avalonia.Controls;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Utilities;
using System;

namespace Mesen.ViewModels
{
	public partial class PsxConfigViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial PsxConfig Config { get; set; }
		[ObservableProperty] public partial PsxConfig OriginalConfig { get; set; }
		[ObservableProperty] public partial PsxConfigTab SelectedTab { get; set; } = 0;

		public Enum[] AvailableControllerTypes => new Enum[] {
			ControllerType.None,
			ControllerType.PsxController,
			ControllerType.PsxDualShock,
			ControllerType.PsxMouse,
			ControllerType.PsxNeGcon,
			ControllerType.PsxGunCon,
			ControllerType.PsxJustifier,
		};

		public PsxConfigViewModel()
		{
			Config = ConfigManager.Config.Psx;
			OriginalConfig = Config.Clone();

			if(Design.IsDesignMode) {
				return;
			}

			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (s, e) => { Config.ApplyConfig(); }));
		}
	}

	public enum PsxConfigTab
	{
		General,
		Input,
		Video
	}
}
