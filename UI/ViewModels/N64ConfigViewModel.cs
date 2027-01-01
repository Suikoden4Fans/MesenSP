using Avalonia.Controls;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Utilities;
using System;

namespace Mesen.ViewModels
{
	public partial class N64ConfigViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial N64Config Config { get; set; }
		[ObservableProperty] public partial N64Config OriginalConfig { get; set; }
		[ObservableProperty] public partial N64ConfigTab SelectedTab { get; set; } = 0;

		public Enum[] AvailableControllerTypes => new Enum[] {
			ControllerType.None,
			ControllerType.N64Controller,
			ControllerType.N64Mouse,
		};

		public N64ConfigViewModel()
		{
			Config = ConfigManager.Config.N64;
			OriginalConfig = Config.Clone();

			if(Design.IsDesignMode) {
				return;
			}

			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (s, e) => { Config.ApplyConfig(); }));
		}
	}

	public enum N64ConfigTab
	{
		General,
		Input,
		Video
	}
}
