using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Config
{
	public class ArcadeControllerConfig : ControllerConfig
	{
		public new ArcadeKeyMapping Mapping1 { get => (ArcadeKeyMapping)_mapping1; set => _mapping1 = value; }
		public new ArcadeKeyMapping Mapping2 { get => (ArcadeKeyMapping)_mapping2; set => _mapping2 = value; }
		public new ArcadeKeyMapping Mapping3 { get => (ArcadeKeyMapping)_mapping3; set => _mapping3 = value; }
		public new ArcadeKeyMapping Mapping4 { get => (ArcadeKeyMapping)_mapping4; set => _mapping4 = value; }

		public ArcadeControllerConfig()
		{
			_mapping1 = new ArcadeKeyMapping();
			_mapping2 = new ArcadeKeyMapping();
			_mapping3 = new ArcadeKeyMapping();
			_mapping4 = new ArcadeKeyMapping();
		}
	}

	/// <summary>
	/// A, B, X and Y are the buttons 1-4, and Select is the coin. The fighting games with 6 buttons have their own keys (Fight1-6): 3 punches
	/// and 3 kicks are in 2 rows, other games would be hard to play with the same keys.
	/// </summary>
	public partial class ArcadeKeyMapping : KeyMapping
	{
		[ObservableProperty] public partial UInt16 Fight1 { get; set; }
		[ObservableProperty] public partial UInt16 Fight2 { get; set; }
		[ObservableProperty] public partial UInt16 Fight3 { get; set; }
		[ObservableProperty] public partial UInt16 Fight4 { get; set; }
		[ObservableProperty] public partial UInt16 Fight5 { get; set; }
		[ObservableProperty] public partial UInt16 Fight6 { get; set; }

		[ObservableProperty] public partial UInt16 TurnLeft { get; set; }
		[ObservableProperty] public partial UInt16 TurnRight { get; set; }

		public UInt16[]? SwitchButtons { get; set; } = null;

		protected override UInt16[]? GetCustomButtons(ControllerType type)
		{
			return type switch {
				ControllerType.ArcadeSwitches => SwitchButtons,

				//Same order as CustomKeys in Core/Arcade/Input/ArcadeController.h
				ControllerType.ArcadeController => new UInt16[] {
					Fight1, Fight2, Fight3, Fight4, Fight5, Fight6,
					TurnLeft, TurnRight
				},
				_ => null
			};
		}

		public override List<CustomKeyMapping> ToCustomKeys(ControllerType type, int mappingIndex)
		{
			if(type != ControllerType.ArcadeSwitches) {
				return new List<CustomKeyMapping>();
			}

			if(SwitchButtons == null) {
				if(mappingIndex == 0) {
					SetDefaultKeys(type, null);
				} else {
					ClearKeys(type);
				}
				if(SwitchButtons == null) {
					return new List<CustomKeyMapping>();
				}
			}

			return Enum.GetValues<ArcadeSwitchButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), SwitchButtons, (int)val)).ToList();
		}

		public override void ClearKeys(ControllerType type)
		{
			if(type == ControllerType.ArcadeSwitches) {
				SwitchButtons = new UInt16[2];
			} else {
				base.ClearKeys(type);
				Fight1 = 0;
				Fight2 = 0;
				Fight3 = 0;
				Fight4 = 0;
				Fight5 = 0;
				Fight6 = 0;
				TurnLeft = 0;
				TurnRight = 0;
			}
		}

		public override UInt16[]? GetDefaultCustomKeys(ControllerType type, KeyPresetType? preset)
		{
			if(type == ControllerType.ArcadeSwitches) {
				return new UInt16[2] {
					InputApi.GetKeyCode("9"),
					InputApi.GetKeyCode("0"),
				};
			}
			return null;
		}

		public override void SetDefaultKeys(ControllerType type, KeyPresetType? preset)
		{
			if(type == ControllerType.ArcadeSwitches) {
				SwitchButtons = GetDefaultCustomKeys(type, preset);
			} else {
				base.SetDefaultKeys(type, preset);
			}
		}
	}

	//Indexes match the CustomKeys order read by the core device
	public enum ArcadeSwitchButtons { ServiceCoin, Test };
}
