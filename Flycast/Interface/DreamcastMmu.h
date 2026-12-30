#pragma once
#include "types.h"

enum class MmuError;
struct TLB_Entry;

//Virtual memory of the programs that aren't made with Windows CE, like the ports made with KallistiOS.
//
//The engine's own functions (fastmmu.cpp) are made for Windows CE: they keep every page that a program has ever used in a table with
//65536 places, and don't know read-only pages. A program that often changes its pages fills this table. The next changes are lost, and its
//data goes to old addresses. Here, only the 64 entries of the processor's own table (UTLB) count, like on the console. The engine calls
//these functions (see patches/mesen.patch).
class DreamcastMmu
{
private:
	static bool _isWindowsCe;
	static bool _isActive; //The virtual memory is on, and this class is in charge of it
	static bool _hasCachedPages;
	static bool _hasPrivilegedPages;

	static void RemoveFromCache(const TLB_Entry& entry);
	static void AddToCache(u32 address, u32 result);

public:
	static constexpr u32 WriteAccess = 0x100;

	static bool IsWindowsCe() { return _isWindowsCe; }

	//A new game, or a state is about to be loaded
	static void Reset();
	static void ProcessStateLoaded();

	//After each change of MMUCR.AT, or when the engine turns the virtual memory on
	static void SetState(bool isEnabled, bool isWindowsCe);

	//Some games only use the table for the store queues: the engine is faster without virtual memory for them
	static bool NeedsVirtualMemory();

	//The program has changed this entry (LDTLB, or the memory that contains the table)
	static void ProcessTableChange(u32 index);
	//The next LDTLB uses another entry (MMUCR.URC). On the console, this number changes each time that the processor uses the table.
	static void SelectNextEntry();
	//MMUCR.TI: the table is empty
	static void ClearTable();

	//Returns nullptr when there is no page for this address. It can be read-only.
	static const TLB_Entry* Find(u32 address, u32& result);
	static MmuError TranslateData(u32 address, bool isWrite, u32& result);
	static MmuError TranslateCode(u32 address, u32& result);
	static MmuError TranslateStoreQueue(u32 address, u32& result);

	//The recompiler's programs keep the addresses of the last pages (mmuAddressLUT), and call this function for the others. access: size,
	//and WriteAccess. Errors go to the program's own exception handler.
	static u32 DYNACALL Lookup(u32 address, u32 access, u32 pc);
	static void ClearCache();

	//The processor has left the privileged mode: some pages can't be used anymore
	static void ProcessUserMode()
	{
		if(_hasPrivilegedPages) {
			ClearCache();
		}
	}
};
