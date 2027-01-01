using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Config
{
	public class N64ControllerConfig : ControllerConfig
	{
		public new N64KeyMapping Mapping1 { get => (N64KeyMapping)_mapping1; set => _mapping1 = value; }
		public new N64KeyMapping Mapping2 { get => (N64KeyMapping)_mapping2; set => _mapping2 = value; }
		public new N64KeyMapping Mapping3 { get => (N64KeyMapping)_mapping3; set => _mapping3 = value; }
		public new N64KeyMapping Mapping4 { get => (N64KeyMapping)_mapping4; set => _mapping4 = value; }

		public N64ControllerConfig()
		{
			_mapping1 = new N64KeyMapping();
			_mapping2 = new N64KeyMapping();
			_mapping3 = new N64KeyMapping();
			_mapping4 = new N64KeyMapping();
		}
	}

	/// <summary>
	/// A, B, L, R, Start and the D-pad are the usual keys. The other keys of the controller (below) are custom keys for the core.
	/// </summary>
	public partial class N64KeyMapping : KeyMapping
	{
		[ObservableProperty] public partial UInt16 Z { get; set; }

		[ObservableProperty] public partial UInt16 CUp { get; set; }
		[ObservableProperty] public partial UInt16 CDown { get; set; }
		[ObservableProperty] public partial UInt16 CLeft { get; set; }
		[ObservableProperty] public partial UInt16 CRight { get; set; }

		[ObservableProperty] public partial UInt16 StickUp { get; set; }
		[ObservableProperty] public partial UInt16 StickDown { get; set; }
		[ObservableProperty] public partial UInt16 StickLeft { get; set; }
		[ObservableProperty] public partial UInt16 StickRight { get; set; }

		public UInt16[]? MouseButtons { get; set; } = null;

		protected override UInt16[]? GetCustomButtons(ControllerType type)
		{
			return type switch {
				ControllerType.N64Mouse => MouseButtons,

				//Same order as CustomKeys in Core/N64/Input/N64Controller.h
				ControllerType.N64Controller => new UInt16[] {
					Z,
					CUp, CDown, CLeft, CRight,
					StickUp, StickDown, StickLeft, StickRight
				},
				_ => null
			};
		}

		public override List<CustomKeyMapping> ToCustomKeys(ControllerType type, int mappingIndex)
		{
			if(type != ControllerType.N64Mouse) {
				return new List<CustomKeyMapping>();
			}

			if(MouseButtons == null) {
				if(mappingIndex == 0) {
					SetDefaultKeys(type, null);
				} else {
					ClearKeys(type);
				}
				if(MouseButtons == null) {
					return new List<CustomKeyMapping>();
				}
			}

			return Enum.GetValues<N64MouseButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), MouseButtons, (int)val)).ToList();
		}

		public override void ClearKeys(ControllerType type)
		{
			if(type == ControllerType.N64Mouse) {
				MouseButtons = new UInt16[2];
			} else {
				base.ClearKeys(type);
				Z = 0;
				CUp = 0;
				CDown = 0;
				CLeft = 0;
				CRight = 0;
				StickUp = 0;
				StickDown = 0;
				StickLeft = 0;
				StickRight = 0;
			}
		}

		public override UInt16[]? GetDefaultCustomKeys(ControllerType type, KeyPresetType? preset)
		{
			if(type == ControllerType.N64Mouse) {
				return new UInt16[2] {
					InputApi.GetKeyCode("Mouse Left"),
					InputApi.GetKeyCode("Mouse Right"),
				};
			}
			return null;
		}

		public override void SetDefaultKeys(ControllerType type, KeyPresetType? preset)
		{
			if(type == ControllerType.N64Mouse) {
				MouseButtons = GetDefaultCustomKeys(type, preset);
			} else {
				base.SetDefaultKeys(type, preset);
			}
		}
	}

	//Indexes match the CustomKeys order read by the core device
	public enum N64MouseButtons { Left, Right };
}
