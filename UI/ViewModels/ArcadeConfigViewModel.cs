using Avalonia.Controls;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Utilities;
using System;

namespace Mesen.ViewModels
{
	public partial class ArcadeConfigViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial ArcadeConfig Config { get; set; }
		[ObservableProperty] public partial ArcadeConfig OriginalConfig { get; set; }
		[ObservableProperty] public partial ArcadeConfigTab SelectedTab { get; set; } = 0;

		public Enum[] AvailableControllerTypes => new Enum[] {
			ControllerType.None,
			ControllerType.ArcadeController,
		};

		public Enum[] AvailableSwitchTypes => new Enum[] {
			ControllerType.ArcadeSwitches,
		};

		public ArcadeConfigViewModel()
		{
			Config = ConfigManager.Config.Arcade;
			OriginalConfig = Config.Clone();

			if(Design.IsDesignMode) {
				return;
			}

			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (s, e) => { Config.ApplyConfig(); }));
		}
	}

	public enum ArcadeConfigTab
	{
		General,
		Input,
		Audio,
		Video
	}
}
