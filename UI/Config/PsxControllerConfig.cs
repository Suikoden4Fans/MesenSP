using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Config
{
	public class PsxControllerConfig : ControllerConfig
	{
		public new PsxKeyMapping Mapping1 { get => (PsxKeyMapping)_mapping1; set => _mapping1 = value; }
		public new PsxKeyMapping Mapping2 { get => (PsxKeyMapping)_mapping2; set => _mapping2 = value; }
		public new PsxKeyMapping Mapping3 { get => (PsxKeyMapping)_mapping3; set => _mapping3 = value; }
		public new PsxKeyMapping Mapping4 { get => (PsxKeyMapping)_mapping4; set => _mapping4 = value; }

		public PsxControllerConfig()
		{
			_mapping1 = new PsxKeyMapping();
			_mapping2 = new PsxKeyMapping();
			_mapping3 = new PsxKeyMapping();
			_mapping4 = new PsxKeyMapping();
		}
	}

	/// <summary>
	/// Controller: A, B, X and Y are the cross, the circle, the square and the triangle, L and R are L1 and R1. The other keys of the
	/// controller (below) are custom keys for the core.
	/// </summary>
	public partial class PsxKeyMapping : KeyMapping
	{
		[ObservableProperty] public partial UInt16 L2 { get; set; }
		[ObservableProperty] public partial UInt16 R2 { get; set; }
		[ObservableProperty] public partial UInt16 L3 { get; set; }
		[ObservableProperty] public partial UInt16 R3 { get; set; }
		[ObservableProperty] public partial UInt16 Analog { get; set; }

		[ObservableProperty] public partial UInt16 LeftStickUp { get; set; }
		[ObservableProperty] public partial UInt16 LeftStickDown { get; set; }
		[ObservableProperty] public partial UInt16 LeftStickLeft { get; set; }
		[ObservableProperty] public partial UInt16 LeftStickRight { get; set; }
		[ObservableProperty] public partial UInt16 RightStickUp { get; set; }
		[ObservableProperty] public partial UInt16 RightStickDown { get; set; }
		[ObservableProperty] public partial UInt16 RightStickLeft { get; set; }
		[ObservableProperty] public partial UInt16 RightStickRight { get; set; }

		public UInt16[]? MouseButtons { get; set; } = null;
		public UInt16[]? LightGunButtons { get; set; } = null;

		private static bool IsLightGun(ControllerType type)
		{
			return type is ControllerType.PsxGunCon or ControllerType.PsxJustifier;
		}

		protected override UInt16[]? GetCustomButtons(ControllerType type)
		{
			if(IsLightGun(type)) {
				return LightGunButtons;
			}

			return type switch {
				ControllerType.PsxMouse => MouseButtons,

				//Same order as CustomKeys in Core/PSX/Input/PsxController.h
				ControllerType.PsxController or ControllerType.PsxDualShock or ControllerType.PsxNeGcon => new UInt16[] {
					L2, R2, L3, R3, Analog,
					LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight,
					RightStickUp, RightStickDown, RightStickLeft, RightStickRight
				},
				_ => null
			};
		}

		public override List<CustomKeyMapping> ToCustomKeys(ControllerType type, int mappingIndex)
		{
			if(type != ControllerType.PsxMouse && !IsLightGun(type)) {
				return new List<CustomKeyMapping>();
			}

			UInt16[]? buttonMappings = GetCustomButtons(type);
			if(buttonMappings == null) {
				if(mappingIndex == 0) {
					SetDefaultKeys(type, null);
				} else {
					ClearKeys(type);
				}

				buttonMappings = GetCustomButtons(type);
				if(buttonMappings == null) {
					return new List<CustomKeyMapping>();
				}
			}

			return type switch {
				ControllerType.PsxMouse => Enum.GetValues<PsxMouseButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), buttonMappings, (int)val)).ToList(),
				ControllerType.PsxJustifier => Enum.GetValues<PsxJustifierButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), buttonMappings, (int)val)).ToList(),
				_ => Enum.GetValues<PsxGunConButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), buttonMappings, (int)val)).ToList()
			};
		}

		public override void ClearKeys(ControllerType type)
		{
			if(type == ControllerType.PsxMouse) {
				MouseButtons = new UInt16[2];
			} else if(IsLightGun(type)) {
				LightGunButtons = new UInt16[4];
			} else {
				base.ClearKeys(type);
				L2 = 0;
				R2 = 0;
				L3 = 0;
				R3 = 0;
				Analog = 0;
				LeftStickUp = 0;
				LeftStickDown = 0;
				LeftStickLeft = 0;
				LeftStickRight = 0;
				RightStickUp = 0;
				RightStickDown = 0;
				RightStickLeft = 0;
				RightStickRight = 0;
			}
		}

		public override UInt16[]? GetDefaultCustomKeys(ControllerType type, KeyPresetType? preset)
		{
			if(type == ControllerType.PsxMouse) {
				return new UInt16[2] {
					InputApi.GetKeyCode("Mouse Left"),
					InputApi.GetKeyCode("Mouse Right"),
				};
			} else if(IsLightGun(type)) {
				return new UInt16[4] {
					InputApi.GetKeyCode("Mouse Left"),
					InputApi.GetKeyCode("Mouse Right"),
					InputApi.GetKeyCode("Mouse Middle"),
					InputApi.GetKeyCode("Enter"),
				};
			}
			return null;
		}

		public override void SetDefaultKeys(ControllerType type, KeyPresetType? preset)
		{
			if(type == ControllerType.PsxMouse) {
				MouseButtons = GetDefaultCustomKeys(type, preset);
			} else if(IsLightGun(type)) {
				LightGunButtons = GetDefaultCustomKeys(type, preset);
			} else {
				base.SetDefaultKeys(type, preset);
			}
		}
	}

	//Indexes match the CustomKeys order read by the core devices
	public enum PsxMouseButtons { Left, Right };
	public enum PsxGunConButtons { Trigger, Reload, A, B };
	public enum PsxJustifierButtons { Trigger, Reload, BackButton, Start };
}
