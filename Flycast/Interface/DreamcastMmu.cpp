#include "DreamcastMmu.h"
#include "emulator.h"
#include "hw/sh4/modules/mmu.h"
#include "hw/sh4/sh4_core.h"

extern u32 sq_remap[64];

bool DreamcastMmu::_isWindowsCe = false;
bool DreamcastMmu::_isActive = false;
bool DreamcastMmu::_hasCachedPages = false;
bool DreamcastMmu::_hasPrivilegedPages = false;

//Parts of mmuAddressLUT (pages of 4 KB) with addresses that the table changes: 00000000-7FFFFFFF, C0000000-DFFFFFFF, and the store queues
static constexpr u32 LowPageCount = 0x80000;
static constexpr u32 HighPageStart = 0xC0000;
static constexpr u32 HighPageCount = 0x24000;

//The entries that the cache was made with
static TLB_Entry knownEntries[64];

//Most accesses use the same page as the previous one
static int lastDataEntry = 0;
static int lastCodeEntry = 0;
static int lastQueueEntry = 0;

static u32 GetMask(const TLB_Entry& entry)
{
	return mmu_mask[entry.Data.SZ1 * 2 + entry.Data.SZ0];
}

static bool IsStoreQueue(u32 address)
{
	return (address & 0xFC000000) == 0xE0000000;
}

static bool IsTranslated(u32 address)
{
	//The memory inside of the processor is at 7C000000
	return fast_reg_lut[address >> 29] == 0 && (address & 0xFC000000) != 0x7C000000;
}

static const TLB_Entry* FindEntry(u32 address, int& lastEntry)
{
	if(mmu_match(address, UTLB[lastEntry].Address, UTLB[lastEntry].Data)) {
		return &UTLB[lastEntry];
	}
	for(int i = 0; i < (int)std::size(UTLB); i++) {
		if(mmu_match(address, UTLB[i].Address, UTLB[i].Data)) {
			lastEntry = i;
			return &UTLB[i];
		}
	}
	return nullptr;
}

static u32 GetPhysicalAddress(const TLB_Entry& entry, u32 address)
{
	u32 mask = GetMask(entry);
	return ((entry.Data.PPN << 10) & mask) | (address & ~mask);
}

static MmuError CheckProtection(const TLB_Entry& entry, bool isWrite)
{
	//PR: bit 1: the page can be used without the privileged mode, bit 0: it can be written
	if((entry.Data.PR & 2) == 0 && Sh4cntx.sr.MD == 0) {
		return MmuError::PROTECTED;
	}
	if(isWrite) {
		if((entry.Data.PR & 1) == 0) {
			return MmuError::PROTECTED;
		} else if(entry.Data.D == 0) {
			return MmuError::FIRSTWRITE;
		}
	}
	return MmuError::NONE;
}

static bool NeedsVirtualMemory(const TLB_Entry& entry)
{
	//The first 2 pages: many arcade games and others have them in the table, and don't use them
	return entry.Data.V == 1 && entry.Address.VPN != 0x30040 && entry.Address.VPN != 0x30000 && entry.Address.VPN != entry.Data.PPN && !IsStoreQueue(entry.Address.VPN << 10);
}

void DreamcastMmu::Reset()
{
	SetState(false, false);
	ProcessStateLoaded();
}

void DreamcastMmu::ProcessStateLoaded()
{
	ClearCache();
	std::copy(std::begin(UTLB), std::end(UTLB), knownEntries);
	lastDataEntry = lastCodeEntry = lastQueueEntry = 0;
}

void DreamcastMmu::SetState(bool isEnabled, bool isWindowsCe)
{
	bool isActive = isEnabled && !isWindowsCe;
	if(isActive != _isActive || isWindowsCe != _isWindowsCe) {
		//Nothing from the other functions can stay, also when another game starts. The engine's own ones don't change the addresses
		//after 80000000.
		std::fill_n(mmuAddressLUT, LowPageCount, 0);
		for(u32 page = HighPageStart; page < HighPageStart + HighPageCount; page++) {
			mmuAddressLUT[page] = isActive ? 0 : page << 12;
		}
		_hasCachedPages = false;
		_hasPrivilegedPages = false;
		_isActive = isActive;
		_isWindowsCe = isWindowsCe;
	}
}

bool DreamcastMmu::NeedsVirtualMemory()
{
	return std::any_of(std::begin(UTLB), std::end(UTLB), [](const TLB_Entry& entry) { return ::NeedsVirtualMemory(entry); });
}

void DreamcastMmu::ProcessTableChange(u32 index)
{
	const TLB_Entry& entry = UTLB[index];
	TLB_Entry& known = knownEntries[index];
	bool isStoreQueue = IsStoreQueue(entry.Address.VPN << 10);
	if(isStoreQueue) {
		//For the games that don't need more than this
		sq_remap[(entry.Address.VPN >> 10) & 0x3F] = entry.Data.PPN << 10;
	}

	//The cache doesn't have the target of the store queues: some games change it thousands of times per second
	CCN_PTEL_type data = known.Data;
	if(isStoreQueue) {
		data.PPN = entry.Data.PPN;
	}
	if(known.Address.reg_data != entry.Address.reg_data || data.reg_data != entry.Data.reg_data) {
		RemoveFromCache(known);
	}
	known = entry;

	if(!mmuOn && CCN_MMUCR.AT == 1 && ::NeedsVirtualMemory(entry)) {
		mmuOn = true;
		mmu_set_state();
		//The instructions that are already translated don't use the table
		emu.getSh4Executor()->ResetCache();
	}
}

void DreamcastMmu::SelectNextEntry()
{
	if(!_isWindowsCe) {
		//URB: the entries that must stay in the table come after this one
		u32 next = (CCN_MMUCR.URC + 1) & 0x3F;
		CCN_MMUCR.URC = next == CCN_MMUCR.URB ? 0 : next;
	}
}

void DreamcastMmu::ClearTable()
{
	for(TLB_Entry& entry : UTLB) {
		entry.Data.V = 0;
	}
	for(TLB_Entry& entry : ITLB) {
		entry.Data.V = 0;
	}
	ProcessStateLoaded();
}

const TLB_Entry* DreamcastMmu::Find(u32 address, u32& result)
{
	//(The debugger's windows also use this function, from another thread)
	int lastEntry = lastDataEntry;
	const TLB_Entry* entry = FindEntry(address, lastEntry);
	if(entry) {
		result = GetPhysicalAddress(*entry, address);
	}
	return entry;
}

MmuError DreamcastMmu::TranslateData(u32 address, bool isWrite, u32& result)
{
	result = address;
	if(isWrite && IsStoreQueue(address)) {
		//This only writes to the processor's own buffer: the real address is needed when the program sends it (PREF)
		if((address & 3) || (CCN_MMUCR.SQMD == 1 && Sh4cntx.sr.MD == 0)) {
			return MmuError::BADADDR;
		}
		const TLB_Entry* entry = FindEntry(address, lastQueueEntry);
		return entry ? CheckProtection(*entry, true) : MmuError::TLB_MISS;
	}

	if(Sh4cntx.sr.MD == 0 && (address & 0x80000000)) {
		return MmuError::BADADDR;
	} else if(!IsTranslated(address)) {
		return MmuError::NONE;
	}

	const TLB_Entry* entry = FindEntry(address, lastDataEntry);
	if(!entry) {
		return MmuError::TLB_MISS;
	}
	result = GetPhysicalAddress(*entry, address);
	if((result & 0x1C000000) == 0x1C000000) {
		//Registers of the processor
		result |= 0xF0000000;
	}
	return CheckProtection(*entry, isWrite);
}

MmuError DreamcastMmu::TranslateCode(u32 address, u32& result)
{
	result = address;
	if(Sh4cntx.sr.MD == 0 && (address & 0x80000000)) {
		return MmuError::BADADDR;
	} else if(fast_reg_lut[address >> 29]) {
		return MmuError::NONE;
	}

	const TLB_Entry* entry = FindEntry(address, lastCodeEntry);
	if(!entry) {
		return MmuError::TLB_MISS;
	}
	result = GetPhysicalAddress(*entry, address);
	return CheckProtection(*entry, false);
}

MmuError DreamcastMmu::TranslateStoreQueue(u32 address, u32& result)
{
	if(CCN_MMUCR.SQMD == 1 && Sh4cntx.sr.MD == 0) {
		return MmuError::BADADDR;
	}
	const TLB_Entry* entry = FindEntry(address, lastQueueEntry);
	if(!entry) {
		return MmuError::TLB_MISS;
	}
	result = GetPhysicalAddress(*entry, address) & ~0x1F;
	return CheckProtection(*entry, false);
}

u32 DYNACALL DreamcastMmu::Lookup(u32 address, u32 access, u32 pc)
{
	bool isWrite = (access & WriteAccess) != 0;
	u32 size = access & ~WriteAccess;
	u32 result;
	MmuError error = (address & (std::min(size, 4u) - 1)) ? MmuError::BADADDR : TranslateData(address, isWrite, result);
	if(error != MmuError::NONE) {
		Sh4cntx.pc = pc;
		DoMMUException(address, error, isWrite ? MMU_TT_DWRITE : MMU_TT_DREAD);
		host_context_t context;
		sh4Dynarec->handleException(context);
		((void (*)())context.pc)(); //Goes to the program's exception handler, and never comes back
		return 0;
	}
	if(isWrite || !IsStoreQueue(address)) {
		AddToCache(address, result);
	}
	return result;
}

void DreamcastMmu::AddToCache(u32 address, u32 result)
{
	bool isStoreQueue = IsStoreQueue(address);
	if(isStoreQueue || IsTranslated(address)) {
		const TLB_Entry& entry = UTLB[isStoreQueue ? lastQueueEntry : lastDataEntry];
		bool isSmallPage = entry.Data.SZ1 == 0 && entry.Data.SZ0 == 0;
		if(isSmallPage || entry.Data.D == 0 || (entry.Data.PR & 1) == 0) {
			//This function must check each access: another one can be an error. Pages of 1 KB don't have their own place in the cache.
			return;
		}
		if((entry.Data.PR & 2) == 0 || (isStoreQueue && CCN_MMUCR.SQMD == 1) || (CCN_MMUCR.SV == 1 && entry.Data.SH == 0)) {
			//(SV: the privileged mode can use the pages of all processes)
			_hasPrivilegedPages = true;
		}
	}
	mmuAddressLUT[address >> 12] = result & ~0xFFF;
	_hasCachedPages = true;
}

void DreamcastMmu::RemoveFromCache(const TLB_Entry& entry)
{
	u32 mask = GetMask(entry);
	u32 address = (entry.Address.VPN << 10) & mask;
	if(_isActive && _hasCachedPages && entry.Data.V && (IsStoreQueue(address) || IsTranslated(address))) {
		std::fill_n(mmuAddressLUT + (address >> 12), std::max(1u, (~mask + 1) >> 12), 0);
	}
}

void DreamcastMmu::ClearCache()
{
	if(_isActive && _hasCachedPages) {
		std::fill_n(mmuAddressLUT, LowPageCount, 0);
		std::fill_n(mmuAddressLUT + HighPageStart, HighPageCount, 0);
	}
	_hasCachedPages = false;
	_hasPrivilegedPages = false;
}
