using Avalonia.Controls;
using Avalonia.Media;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Utilities;
using Microsoft.VisualBasic;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.ViewModels
{
	/// <summary>One of the switches of an arcade game</summary>
	public partial class ArcadeSwitchViewModel : ViewModelBase
	{
		private readonly ArcadeSwitchInfo _info;

		public string Name => _info.Name;
		public List<string> Options => _info.Labels;
		[ObservableProperty] public partial int SelectedOption { get; set; }
		[ObservableProperty] public partial bool IsVisible { get; set; }

		public ArcadeSwitchViewModel(ArcadeSwitchInfo info)
		{
			_info = info;
		}

		public void Load(UInt32 switches)
		{
			IsVisible = _info.IsActive(switches);
			SelectedOption = Math.Max(0, _info.Values.IndexOf(switches & _info.Mask));
		}

		public UInt32 Apply(UInt32 switches)
		{
			return SelectedOption >= 0 && SelectedOption < _info.Values.Count ? (switches & ~_info.Mask) | _info.Values[SelectedOption] : switches;
		}
	}

	public partial class GameConfigViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial GameConfig Config { get; set; }
		public GameDipSwitches DipSwitches { get; }

		//Arcade games: the switches come from the core's list of games
		public List<ArcadeSwitchViewModel> ArcadeSwitches { get; } = new();
		public int SelectedTab { get; set; }
		private readonly UInt32 _defaultSwitches;
		private UInt32 _switches;
		private bool _isLoading;

		public GameConfigViewModel()
		{
			if(Design.IsDesignMode) {
				Config = new();
				DipSwitches = new();
				return;
			}

			Config = GameConfig.LoadGameConfig(MainWindowViewModel.Instance.RomInfo);
			DipSwitches = DipSwitchDatabase.GetGameDipswitches(MainWindowViewModel.Instance.RomInfo.DipSwitches);

			uint value = Config.DipSwitches;
			foreach(DipSwitchDefinition def in DipSwitches.DipSwitches) {
				def.SelectedOption = (int)(value & (def.Options.Count - 1));

				//Shift bits
				value /= (uint)def.Options.Count;
			}

			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (s, e) => Config.ApplyConfig()));

			if(MainWindowViewModel.Instance.RomInfo.ConsoleType == Interop.ConsoleType.Arcade) {
				ArcadeGameInfo info = ArcadeGameInfo.Load();
				_defaultSwitches = info.DefaultSwitches;
				ArcadeSwitches = info.Switches.Select(x => new ArcadeSwitchViewModel(x)).ToList();
				SelectedTab = ArcadeSwitches.Count > 0 ? 2 : 0;
				LoadArcadeSwitches((Config.DipSwitches & ArcadeGameInfo.SwitchesAreSet) != 0 ? Config.DipSwitches : _defaultSwitches);
				foreach(ArcadeSwitchViewModel arcadeSwitch in ArcadeSwitches) {
					arcadeSwitch.PropertyChanged += (s, e) => {
						if(e.PropertyName == nameof(ArcadeSwitchViewModel.SelectedOption) && !_isLoading) {
							//Some switches give another meaning to the other ones
							LoadArcadeSwitches(arcadeSwitch.Apply(_switches));
						}
					};
				}
			}
		}

		private void LoadArcadeSwitches(UInt32 switches)
		{
			_isLoading = true;
			_switches = switches & 0xFFFFFF;
			foreach(ArcadeSwitchViewModel arcadeSwitch in ArcadeSwitches) {
				arcadeSwitch.Load(_switches);
			}
			_isLoading = false;
		}

		public void ResetArcadeSwitches()
		{
			LoadArcadeSwitches(_defaultSwitches);
		}

		public void Save()
		{
			if(ArcadeSwitches.Count > 0) {
				Config.DipSwitches = _switches == _defaultSwitches ? 0 : (_switches | ArcadeGameInfo.SwitchesAreSet);
				Config.Save();
				return;
			}

			uint value = 0;
			for(int i = DipSwitches.DipSwitches.Count - 1; i >= 0; i--) {
				DipSwitchDefinition def = DipSwitches.DipSwitches[i];
				value *= (uint)def.Options.Count;

				value |= (uint)def.SelectedOption;
			}
			Config.DipSwitches = value;
			Config.Save();
		}
	}
}
