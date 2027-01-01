using Avalonia;
using Avalonia.Controls;
using Avalonia.Data;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Mesen.Interop;
using Mesen.Utilities;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.CompilerServices;

namespace Mesen.Windows
{
	public class AboutWindow : MesenWindow
	{
		public string Version { get; }
		public string BuildDate { get; }
		public string RuntimeVersion { get; }
		public string BuildSha { get; }
		public string BuildShortSha { get; }
		public List<AboutListEntry> LibraryList { get; }
		public List<AboutListEntry> AcknowledgeList { get; }

		public AboutWindow()
		{
			Version = UpdateHelper.GetVersion().ToString();
			BuildDate = EmuApi.GetMesenBuildDate();
			RuntimeVersion = ".NET " + Environment.Version;
			RuntimeVersion += RuntimeFeature.IsDynamicCodeSupported ? " (JIT)" : " (AOT)";

			string? commitHash = UpdateHelper.GetCommitHash();
			BuildSha = commitHash ?? "";
			BuildShortSha = commitHash?.Substring(0, 7) ?? "";

			LibraryList = new List<AboutListEntry>() {
				new("Avalonia", "", "MIT", "https://github.com/AvaloniaUI/Avalonia"),
				new("AvaloniaEdit", "", "MIT", "https://github.com/AvaloniaUI/AvaloniaEdit"),
				new("ColorPicker", "", "MIT", "https://github.com/wieslawsoltes/ThemeEditor/tree/master/src/ThemeEditor.Controls.ColorPicker"),
				new("Dock.Avalonia", "", "MIT", "https://github.com/wieslawsoltes/Dock"),
				new("DataBox", "", "MIT", "https://github.com/wieslawsoltes/DataBox"),
				new("ReactiveUI", "", "MIT", "https://github.com/reactiveui/ReactiveUI"),
				new("SkiaSharp", "", "MIT", "https://github.com/mono/SkiaSharp"),
				new("Skia", "", "BSD", "https://github.com/google/skia"),
				new("DynamicData", "", "MIT", "https://github.com/reactivemarbles/DynamicData"),
				new("HarfBuzz", "", "MIT", "https://github.com/harfbuzz/harfbuzz"),
				new("miniz", "", "MIT", "https://github.com/richgel999/miniz"),
				new("libspng", "","BSD", "https://github.com/randy408/libspng"),
				new("Lua", "","MIT", "https://www.lua.org"),
				new("7-Zip", "","Public domain", "https://www.7-zip.org/"),
				new("scale2x", "","GPL2+", "https://github.com/amadvance/scale2x/"),
				new("Super Eagle + 2xSai", "", "GPL3", "https://vdnoort.home.xs4all.nl/emulation/2xsai/"),
				new("xBRZ", "","GPL3", "https://sourceforge.net/projects/xbrz/"),
				new("blip_buf", "blargg", "LGPL", "http://slack.net/~ant/"),
				new("nes_ntsc", "blargg", "LGPL", "http://slack.net/~ant/"),
				new("snes_ntsc", "blargg", "LGPL", "http://slack.net/~ant/"),
				new("stb_vorbis", "", "Public domain", "https://github.com/nothings/stb"),
				new("emu2413", "Mitsukata Okazaki", "MIT", "https://github.com/digital-sound-antiques/emu2413"),
				new("SDD-1 Decomp. (Andreas Naive)", "Andreas Naive", "Public domain", ""),
				new("LED Icons", "", "CC BY 4.0", "http://led24.de"),
				new("SDL2", "", "zlib", "https://www.libsdl.org/"),
				new("magic_enum", "", "MIT", "https://github.com/Neargye/magic_enum"),
				new("ZMBV Codec (DOSBox)", "", "GPL2+", "https://www.dosbox.com/"),
				new("CSCD Codec (lsnes)", "", "GPL2+", "https://repo.or.cz/lsnes.git"),
				new("kissfft", "", "BSD 3-clause", "https://github.com/mborgerding/kissfft"),
				new("orfanidis_eq", "", "MIT", "https://github.com/thedrgreenthumb/orfanidis_eq"),
				new("ELFSharp", "", "MIT", "https://github.com/konrad-kruczynski/elfsharp"),
				new("ymfm", "", "BSD 3-clause", "https://github.com/aaronsgiles/ymfm"),
				new("GBA Multiply Algo (zaydlang)", "", "zlib", "https://github.com/zaydlang/multiplication-algorithm/"),
				new("librashader", "", "MPL-2.0", "https://github.com/SnowflakePowered/librashader/"),
				new("Nuked-OPN2", "Nuke.YKT", "LGPL 2.1+", "https://github.com/nukeykt/Nuked-OPN2"),
				new("melonDS", "Arisotura and the melonDS team", "GPL3+", "https://github.com/melonDS-emu/melonDS"),
				new("FreeBIOS (Gilead Kutnick)", "Gilead Kutnick", "BSD 2-clause", "https://github.com/melonDS-emu/melonDS/tree/master/freebios"),
				new("Teakra", "Weiyi Wang", "MIT", "https://github.com/wwylele/teakra"),
				new("Beetle Saturn (Mednafen)", "Mednafen team, libretro team", "GPL2+", "https://github.com/libretro/beetle-saturn-libretro"),
				new("Flycast", "flyinghead, the reicast team", "GPL2+", "https://github.com/flyinghead/flycast"),
				new("Mednafen (PlayStation)", "Mednafen team", "GPL2+", "https://mednafen.github.io/"),
				new("OpenBIOS (PCSX-Redux)", "PCSX-Redux authors", "MIT", "https://github.com/grumpycoders/pcsx-redux"),
				new("ares (Nintendo 64)", "ares team, Near", "ISC", "https://github.com/ares-emulator/ares"),
				new("paraLLEl-RDP", "Hans-Kristian Arntzen", "MIT", "https://github.com/Themaister/parallel-rdp"),
				new("MAME (Capcom CPS1, OKI 6295)", "Paul Leaman, Nicola Salmoria, Andrew Gardner, Aaron Giles", "BSD 3-clause", "https://github.com/mamedev/mame"),
				new("QSound emulation", "superctr, Valley Bell", "BSD 3-clause", "https://github.com/ValleyBell/qsound-hle"),
				new("Granite", "Hans-Kristian Arntzen", "MIT", "https://github.com/Themaister/Granite"),
				new("volk", "Arseny Kapoulkine", "MIT", "https://github.com/zeux/volk"),
				new("sljit", "Zoltan Herczeg", "BSD 2-clause", "https://github.com/zherczeg/sljit"),
				new("SSE2NEON", "SSE2NEON contributors", "MIT", "https://github.com/DLTcollab/sse2neon"),
				new("GLM", "G-Truc Creation", "MIT", "https://github.com/g-truc/glm"),
				new("Nowide", "Artyom Beilis, Alexander Grund", "Boost", "https://github.com/boostorg/nowide"),
				new("Xbyak", "MITSUNARI Shigeo", "BSD 3-clause", "https://github.com/herumi/xbyak"),
				new("xxHash", "Yann Collet", "BSD 2-clause", "https://github.com/Cyan4973/xxHash"),
				new("libretro-common", "The RetroArch team", "MIT", "https://github.com/libretro/libretro-common"),
				new("Tremor", "Xiph.org Foundation", "BSD 3-clause", "https://gitlab.xiph.org/xiph/tremor"),
				new("FatFs", "ChaN", "BSD-style", "http://elm-chan.org/fsw/ff/"),
				new("Stella", "The Stella Team", "GPL2+", "https://github.com/stella-emu/stella"),
				new("k7800 (Jamie Blanks)", "Jamie Blanks", "MIT", "https://github.com/MiSTer-devel/Atari7800_MiSTer"),
				new("Gearlynx", "Ignacio Sanchez", "GPL3+", "https://github.com/drhelius/Gearlynx"),
				new("Felix", "Waldemar Pawlaszek", "MIT", "https://github.com/laoo/Felix"),
			};

			LibraryList.Sort((a, b) => a.Name.CompareTo(b.Name));

			AcknowledgeList = new List<AboutListEntry>() {
				new("ares (Near)", "Near", "ISC", "https://github.com/ares-emulator/ares"),
				new("NesDev Wiki/Forums Contributors", "", "", "https://www.nesdev.org/"),
				new("SameBoy (LIJI32)", "LIJI32", "MIT", "https://github.com/LIJI32/SameBoy"),
				new("BizHawk (PCEHawk)", "", "MIT", "https://github.com/TASEmulators/BizHawk"),
				new("FrankenGraphics", "", "Mesen icon", "https://www.patreon.com/frankengraphics"),
				new("Mighty Mo", "", "Cheat DB", ""),
				new("Brian Gyss (Mega Drive, Sega CD, 32X)", "Brian Gyss", "GPL3", "https://github.com/bgyss/MesenCE"),
				new("Shadow501 (Atari 2600, 7800, Lynx, NDS, Saturn, Dreamcast, PlayStation, Nintendo 64, Arcade CPS1)", "Shadow501", "GPL3", "https://github.com/Suikoden4Fans/MesenSP"),
				new("Mesen (Sour)", "Sour", "GPL3", "https://github.com/SourMesen/Mesen2"),
				new("Mesen Community Edition", "", "GPL3", "https://github.com/nesdev-org/MesenCE"),
			};
			AcknowledgeList.Sort((a, b) => a.Name.CompareTo(b.Name));

			InitializeComponent();

			this.GetControl<TextBlock>("lblCopyright").Text = $"Copyright 2014-2026 Sour, 2026{(DateTime.Now.Year > 2026 ? "-" + DateTime.Now.Year : "")} contributors";
		}

		private void InitializeComponent()
		{
			AvaloniaXamlLoader.Load(this);
		}

		private void BtnOk_OnClick(object? sender, RoutedEventArgs e)
		{
			Close();
		}

		private void OnLinkPressed(object? sender, PointerPressedEventArgs e)
		{
			if(sender is TextBlock text && text.DataContext is AboutListEntry entry) {
				ApplicationHelper.OpenBrowser(entry.Url);
			}
		}

		private void OnMesenLinkTapped(object? sender, TappedEventArgs e)
		{
			ApplicationHelper.OpenBrowser("https://github.com/Suikoden4Fans/MesenSP");
		}

		private void OnCommitLinkTapped(object? sender, TappedEventArgs e)
		{
			ApplicationHelper.OpenBrowser("https://github.com/Suikoden4Fans/MesenSP/commit/" + BuildSha);
		}
	}

	public class AboutListEntry
	{
		public AboutListEntry(string name, string author, string note, string url)
		{
			Name = name;
			Author = author;
			Note = note;
			Url = url;
		}

		public string Name { get; set; } = "";
		public string Author { get; set; } = "";
		public string Note { get; set; } = "";
		public string Url { get; set; } = "";
	}
}
