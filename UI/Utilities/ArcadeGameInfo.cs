using Mesen.Interop;
using System;
using System.Collections.Generic;
using System.Globalization;

namespace Mesen.Utilities;

/// <summary>A setting that the owner of an arcade machine chooses with the switches on the board</summary>
public record ArcadeSwitchInfo(string Name, UInt32 Mask, UInt32 ConditionMask, UInt32 ConditionValue, bool ConditionEquals, List<UInt32> Values, List<string> Labels)
{
	/// <summary>False when another switch gives a different meaning to this one (test modes of some games)</summary>
	public bool IsActive(UInt32 switches)
	{
		return ((switches & ConditionMask) == ConditionValue) == ConditionEquals;
	}
}

/// <summary>Title and switches of the arcade game that is running (ArcadeConsole::GetDescription in the core)</summary>
public class ArcadeGameInfo
{
	/// <summary>Set in GameConfig.DipSwitches when the user has chosen the positions, otherwise the core uses the normal ones</summary>
	public const UInt32 SwitchesAreSet = 0x80000000;

	public string Title { get; private set; } = "";
	public UInt32 DefaultSwitches { get; private set; }
	public List<ArcadeSwitchInfo> Switches { get; } = new();

	public static ArcadeGameInfo Load()
	{
		ArcadeGameInfo info = new();
		string[] lines = EmuApi.GetArcadeGameInfo().Split('\n');
		string[] header = lines[0].Split('\t');
		if(header.Length < 2) {
			return info;
		}

		info.Title = header[0];
		info.DefaultSwitches = ParseNumber(header[1]);
		for(int i = 1; i < lines.Length; i++) {
			string[] fields = lines[i].Split('\t');
			List<UInt32> values = new();
			List<string> labels = new();
			for(int j = 5; j + 1 < fields.Length; j += 2) {
				values.Add(ParseNumber(fields[j]));
				labels.Add(fields[j + 1]);
			}
			info.Switches.Add(new ArcadeSwitchInfo(fields[0], ParseNumber(fields[1]), ParseNumber(fields[2]), ParseNumber(fields[3]), fields[4] == "1", values, labels));
		}
		return info;
	}

	private static UInt32 ParseNumber(string text)
	{
		return UInt32.Parse(text, CultureInfo.InvariantCulture);
	}
}
