/* What the test programs use of the PlayStation. Sources: "PlayStation Specifications" (psx-spx, Martin Korth), Sony's "Run-time Library
	Overview" (names of the functions of the processor for the 3D calculations). */
#pragma once

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;

#define REG8(addr) (*(volatile u8*)(addr))
#define REG16(addr) (*(volatile u16*)(addr))
#define REG32(addr) (*(volatile u32*)(addr))

#define SCRATCHPAD 0x1F800000

/* Results of the programs, read by psx-check */
#define RESULT(i) REG32(0x80100000 + (i) * 4)

#define JOY_DATA REG8(0x1F801040)
#define JOY_STAT REG32(0x1F801044)
#define JOY_MODE REG16(0x1F801048)
#define JOY_CTRL REG16(0x1F80104A)
#define JOY_BAUD REG16(0x1F80104E)

#define I_STAT REG32(0x1F801070)
#define I_MASK REG32(0x1F801074)

#define DMA_MADR(channel) REG32(0x1F801080 + (channel) * 16)
#define DMA_BCR(channel) REG32(0x1F801084 + (channel) * 16)
#define DMA_CHCR(channel) REG32(0x1F801088 + (channel) * 16)
#define DMA_DPCR REG32(0x1F8010F0)
#define DMA_DICR REG32(0x1F8010F4)

#define TIMER_VALUE(i) REG32(0x1F801100 + (i) * 16)
#define TIMER_MODE(i) REG32(0x1F801104 + (i) * 16)
#define TIMER_TARGET(i) REG32(0x1F801108 + (i) * 16)

#define CD_INDEX REG8(0x1F801800)
#define CD_REG(i) REG8(0x1F801800 + (i))

#define GPU_GP0 REG32(0x1F801810)
#define GPU_GP1 REG32(0x1F801814)
#define GPU_READ REG32(0x1F801810)
#define GPU_STAT REG32(0x1F801814)

#define MDEC_DATA REG32(0x1F801820)
#define MDEC_CTRL REG32(0x1F801824)

#define SPU_VOICE(voice, reg) REG16(0x1F801C00 + (voice) * 16 + (reg))
#define SPU(reg) REG16(0x1F801C00 + (reg))

/* Between two accesses that must not be put together or removed */
#define BARRIER() __asm__ volatile("" : : : "memory")

#define RGB24(r, g, b) (((u32)(r) & 255) | (((u32)(g) & 255) << 8) | (((u32)(b) & 255) << 16))
#define RGB15(r, g, b) ((u16)((r) | ((g) << 5) | ((b) << 10)))
#define XY(x, y) (((u32)(x) & 0xFFFF) | ((u32)(y) << 16))

static inline void wait_vblank(void)
{
	while(!(I_STAT & 1)) {
	}
	I_STAT = ~1u;
}

static inline void delay(u32 count)
{
	volatile u32 i;
	for(i = 0; i < count; i++) {
	}
}
