using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace Mesen.Utilities;

class DependencyHelper
{
	private const string _extractMutexName = "Local\\{7C3C7E43-3F0B-4E8C-9D5A-5B0E5E6C2A18}";

	/// <summary>A library that couldn't be replaced by the one of this version</summary>
	public static string? OutdatedLibrary { get; private set; }

	public static void ExtractNativeDependencies(string dest)
	{
		if(!OperatingSystem.IsWindows()) {
			ExtractFiles(dest);
			return;
		}

		//The first start of a new version takes longer, and the user can start it again in this time: the second one waits until the files are
		//complete
		using Mutex mutex = new(false, _extractMutexName);
		bool isOwner = false;
		try {
			isOwner = mutex.WaitOne(30000);
		} catch(AbandonedMutexException) {
			//The other one was stopped before its end
			isOwner = true;
		}

		try {
			ExtractFiles(dest);
		} finally {
			if(isOwner) {
				mutex.ReleaseMutex();
			}
		}
	}

	private static void ExtractFile(ZipArchiveEntry entry, string path)
	{
		try {
			entry.ExtractToFile(path, true);
		} catch(Exception ex) when(OperatingSystem.IsWindows() && ex is IOException or UnauthorizedAccessException && File.Exists(path)) {
			//Windows doesn't allow to change a file that another program uses (a window of the previous version, OneDrive, a virus scanner...), but it
			//can get another name
			File.Move(path, GetOldFiles(path).First(file => !File.Exists(file)));
			entry.ExtractToFile(path, true);
		}
	}

	private static IEnumerable<string> GetOldFiles(string path)
	{
		return Enumerable.Range(1, 9).Select(number => path + ".old" + number);
	}

	private static void DeleteOldFiles(string path)
	{
		foreach(string file in GetOldFiles(path).Where(File.Exists)) {
			try {
				File.Delete(file);
			} catch {
				//Still in use
			}
		}
	}

	/// <summary>Returns true if Windows can't load a library because another program writes to it</summary>
	public static bool IsInUse(string path)
	{
		const int sharingViolation = unchecked((int)0x80070020);
		try {
			//Same access as for loading it
			using FileStream file = new(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
			return false;
		} catch(IOException ex) {
			return ex.HResult == sharingViolation;
		} catch {
			return false;
		}
	}

	public static IntPtr LoadLibrary(string path)
	{
		//After an update, other programs open the new file for a moment: OneDrive (the folder of the settings is often one of its folders), a virus
		//scanner... Windows can't load it then.
		for(int i = 0; i < 200; i++) {
			try {
				return NativeLibrary.Load(path);
			} catch(DllNotFoundException) when(OperatingSystem.IsWindows() && File.Exists(path) && (i < 5 || IsInUse(path))) {
				Thread.Sleep(100);
			}
		}
		return NativeLibrary.Load(path);
	}

	private static void ExtractFiles(string dest)
	{
		using(Stream? depStream = Assembly.GetExecutingAssembly().GetManifestResourceStream("Mesen.Dependencies.zip")) {
			if(depStream == null) {
				throw new Exception("Missing dependencies.zip");
			}

#if DEBUG
			try {
				//In builds done via VS (without the "OptimizeUi" flag), the core is not embedded in the .exe (to improve build performance)
				//Copy it directly from the bin folder to the home folder
				string[] extensions = new string[] { ".dll", ".so", "dylib" };
				foreach(string ext in extensions) {
					string src = Path.Join(Program.OriginalFolder, "MesenCore" + ext);
					if(File.Exists(src)) {
						File.Copy(src, Path.Join(dest, "MesenCore" + ext), true);
					}
				}
			} catch { }
#endif

			using ZipArchive zip = new(depStream);
			foreach(ZipArchiveEntry entry in zip.Entries) {
				string path = Path.Combine(dest, entry.FullName);
				bool isLibrary = Path.GetExtension(path).Equals(".dll", StringComparison.OrdinalIgnoreCase);
				try {
					if(entry.FullName.StartsWith("Internal")) {
						continue;
					}

					if(isLibrary) {
						DeleteOldFiles(path);
					}
					entry.ExternalAttributes = 0;
					if(File.Exists(path)) {
						if(Path.GetExtension(path)?.ToLower() == ".bin") {
							//Don't overwrite BS-X bin files if they already exist on the disk
							continue;
						}

						FileInfo fileInfo = new(path);
						if(fileInfo.LastWriteTime != entry.LastWriteTime || fileInfo.Length != entry.Length) {
							ExtractFile(entry, path);
						}
					} else {
						string? folderName = Path.GetDirectoryName(path);
						if(folderName != null && !Directory.Exists(folderName)) {
							//Create any missing directory (e.g Satellaview)
							Directory.CreateDirectory(folderName);
						}
						entry.ExtractToFile(path, true);
					}
				} catch {
					if(isLibrary && File.Exists(path)) {
						OutdatedLibrary = path;
					}
				}
			}
		}
	}

	public static string? GetFileContent(string filename)
	{
		using Stream? depStream = Assembly.GetExecutingAssembly().GetManifestResourceStream("Mesen.Dependencies.zip");
		if(depStream != null) {
			using ZipArchive zip = new(depStream);
			foreach(ZipArchiveEntry entry in zip.Entries) {
				if(entry.Name == filename) {
					using Stream entryStream = entry.Open();
					using StreamReader reader = new StreamReader(entryStream);
					return reader.ReadToEnd();
				}
			}
		}
		return null;
	}
}
