//What the register views of the debugger need from the application and from the core
using Mesen.Interop;
using System;
using System.ComponentModel;
using System.Linq;

namespace CommunityToolkit.Mvvm.ComponentModel { }

namespace Mesen.ViewModels
{
	public class ViewModelBase : INotifyPropertyChanged
	{
		public event PropertyChangedEventHandler? PropertyChanged;
		protected void OnPropertyChanged(string name) => PropertyChanged?.Invoke(this, new(name));
	}
}

namespace Mesen.Utilities
{
	public static class ReactiveExtensions
	{
		public static void ObserveProp(this INotifyPropertyChanged obj, string property, Action action) => obj.ObserveProp([property], action);

		public static void ObserveProp(this INotifyPropertyChanged obj, string[] properties, Action action)
		{
			obj.PropertyChanged += (s, e) => {
				if(properties.Contains(e.PropertyName)) {
					action();
				}
			};
		}
	}
}

namespace Mesen.Interop
{
	public interface BaseState { }

	public enum CpuType { N64, N64Rsp }

	public enum MemoryType { N64Memory }

	public static class DebugApi
	{
		//The state of the console
		public static N64CpuState Cpu;
		public static N64RspState Rsp;

		//Number of times that the view has changed it
		public static int ChangeCount;

		public static T GetCpuState<T>(CpuType cpuType) where T : struct, BaseState
		{
			if(cpuType == CpuType.N64Rsp) {
				N64RspState rsp = Rsp;
				rsp.R = (UInt32[])rsp.R.Clone();
				rsp.V = (UInt16[])rsp.V.Clone();
				rsp.Accumulator = (UInt16[])rsp.Accumulator.Clone();
				return (T)(object)rsp;
			}
			N64CpuState cpu = Cpu;
			cpu.R = (UInt64[])cpu.R.Clone();
			cpu.Cop0 = (UInt64[])cpu.Cop0.Clone();
			cpu.F = (UInt64[])cpu.F.Clone();
			return (T)(object)cpu;
		}

		public static T GetPpuState<T>(CpuType cpuType) where T : struct, BaseState => default;

		public static void SetCpuState(BaseState state, CpuType cpuType)
		{
			ChangeCount++;
			if(cpuType == CpuType.N64Rsp) {
				Rsp = (N64RspState)state;
			} else {
				Cpu = (N64CpuState)state;
			}
		}

		public static byte[] GetMemoryValues(MemoryType memoryType, UInt32 start, UInt32 end) => new byte[end - start + 1];
	}
}
