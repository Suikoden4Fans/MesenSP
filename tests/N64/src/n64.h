/* What the test programs use of the Nintendo 64. Source: the N64brew wiki (n64brew.dev). */
#pragma once

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;
typedef signed long long s64;

#define REG32(addr) (*(volatile u32*)(addr))

/* $80000000: with the processor's cache, $A0000000: without */
#define CACHED(addr) ((void*)(0x80000000 | ((u32)(addr) & 0x1FFFFFFF)))
#define UNCACHED(addr) ((void*)(0xA0000000 | ((u32)(addr) & 0x1FFFFFFF)))
#define PHYSICAL(addr) ((u32)(addr) & 0x1FFFFFFF)

/* Results of the programs, read by n64-check */
#define RESULT(i) REG32(0xA0300000 + (i) * 4)

#define DMEM 0xA4000000
#define IMEM 0xA4001000

#define SP_MEM_ADDR REG32(0xA4040000)
#define SP_DRAM_ADDR REG32(0xA4040004)
#define SP_RD_LEN REG32(0xA4040008)
#define SP_WR_LEN REG32(0xA404000C)
#define SP_STATUS REG32(0xA4040010)
#define SP_DMA_BUSY REG32(0xA4040018)
#define SP_PC REG32(0xA4080000)

#define DPC_START REG32(0xA4100000)
#define DPC_END REG32(0xA4100004)
#define DPC_STATUS REG32(0xA410000C)

#define MI_MODE REG32(0xA4300000)
#define MI_INTERRUPT REG32(0xA4300008)
#define MI_MASK REG32(0xA430000C)

#define VI_CONTROL REG32(0xA4400000)
#define VI_ORIGIN REG32(0xA4400004)
#define VI_WIDTH REG32(0xA4400008)
#define VI_V_INTR REG32(0xA440000C)
#define VI_V_CURRENT REG32(0xA4400010)
#define VI_BURST REG32(0xA4400014)
#define VI_V_SYNC REG32(0xA4400018)
#define VI_H_SYNC REG32(0xA440001C)
#define VI_H_SYNC_LEAP REG32(0xA4400020)
#define VI_H_VIDEO REG32(0xA4400024)
#define VI_V_VIDEO REG32(0xA4400028)
#define VI_V_BURST REG32(0xA440002C)
#define VI_X_SCALE REG32(0xA4400030)
#define VI_Y_SCALE REG32(0xA4400034)

#define AI_DRAM_ADDR REG32(0xA4500000)
#define AI_LENGTH REG32(0xA4500004)
#define AI_CONTROL REG32(0xA4500008)
#define AI_STATUS REG32(0xA450000C)
#define AI_DACRATE REG32(0xA4500010)
#define AI_BITRATE REG32(0xA4500014)

#define PI_DRAM_ADDR REG32(0xA4600000)
#define PI_CART_ADDR REG32(0xA4600004)
#define PI_RD_LEN REG32(0xA4600008)
#define PI_WR_LEN REG32(0xA460000C)
#define PI_STATUS REG32(0xA4600010)
#define PI_DOM2_LATCH REG32(0xA4600024)
#define PI_DOM2_PULSE REG32(0xA4600028)
#define PI_DOM2_PAGE REG32(0xA460002C)
#define PI_DOM2_RELEASE REG32(0xA4600030)

#define SI_DRAM_ADDR REG32(0xA4800000)
#define SI_PIF_RD64 REG32(0xA4800004)
#define SI_PIF_WR64 REG32(0xA4800010)
#define SI_STATUS REG32(0xA4800018)
#define PIF_RAM 0x1FC007C0

#define SAVE_MEMORY 0xA8000000
#define CARTRIDGE 0xB0000000

/* Between two accesses that must not be put together or removed */
#define BARRIER() __asm__ volatile("" : : : "memory")

/* Writes the data of the cache to the RAM (hit write back invalidate), or forgets it (hit invalidate) */
static inline void cache_write(void* address, u32 size)
{
	u32 start = (u32)address & ~15u;
	for(u32 i = start; i < (u32)address + size; i += 16) {
		__asm__ volatile("cache 0x15, 0(%0)" : : "r"(i));
	}
}

static inline void cache_forget(void* address, u32 size)
{
	u32 start = (u32)address & ~15u;
	for(u32 i = start; i < (u32)address + size; i += 16) {
		__asm__ volatile("cache 0x11, 0(%0)" : : "r"(i));
	}
}

static inline void wait_vblank(void)
{
	while(!(MI_INTERRUPT & 8)) {
	}
	VI_V_CURRENT = 0;
}

static inline void pi_wait(void)
{
	while(PI_STATUS & 3) {
	}
}

static inline void si_wait(void)
{
	while(SI_STATUS & 3) {
	}
}

static inline void sp_dma_wait(void)
{
	while(SP_DMA_BUSY & 1) {
	}
}
