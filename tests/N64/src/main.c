/* The Nintendo 64 test programs: TEST selects one of them (see PROGRAMS in ../build.py). n64-check compares their picture, memory and
	sound with the recorded ones, and checks the values of RESULT (tools/n64-check/features.h). */
#include "n64.h"

enum
{
	TEST_PROCESSOR,
	TEST_VIDEO,
	TEST_GRAPHICS,
	TEST_RSP,
	TEST_SOUND,
	TEST_INPUT,
	TEST_SAVES,
	TEST_WRITES,
	TEST_MEMORY
};

#define FRAMEBUFFER ((u16*)0xA0100000)
#define RGB16(r, g, b) ((u16)(((r) << 11) | ((g) << 6) | ((b) << 1) | 1))

extern volatile u32 exception_count;
extern volatile u32 exception_cause;
extern volatile u32 exception_address;

/* The console writes its type here: 0 = PAL, 1 = NTSC (see the start program) */
static int is_pal(void)
{
	return REG32(0xA0000300) == 0;
}

static void copy(void* target, const void* source, u32 size)
{
	u8* out = target;
	const u8* in = source;
	while(size--) {
		*out++ = *in++;
	}
}

static void fill16(volatile u16* target, u32 count, u16 value)
{
	while(count--) {
		*target++ = value;
	}
}

/* mode: 2 = 16 bits for each pixel, 3 = 32 bits */
static void set_video_mode(u32 mode, void* picture, u32 width, int is_interlaced)
{
	const u32 pal = is_pal();
	VI_CONTROL = 0;
	VI_ORIGIN = PHYSICAL(picture);
	VI_WIDTH = is_interlaced ? width * 2 : width;
	VI_V_INTR = 2;
	VI_BURST = pal ? 0x0404233A : 0x03E52239;
	VI_V_SYNC = (pal ? 0x271 : 0x20D) - (is_interlaced ? 1 : 0);
	VI_H_SYNC = pal ? 0x00150C69 : 0x00000C15;
	VI_H_SYNC_LEAP = pal ? 0x0C6F0C6E : 0x0C150C15;
	VI_H_VIDEO = pal ? 0x00800300 : 0x006C02EC;
	VI_V_VIDEO = pal ? 0x005F0239 : 0x002501FF;
	VI_V_BURST = pal ? 0x0009026B : 0x000E0204;
	VI_X_SCALE = (width * 1024 + 320) / 640;
	VI_Y_SCALE = 0x400;
	VI_CONTROL = 0x3200 | (is_interlaced ? 0x40 : 0) | mode;
}

/* 8 bars, a white line at the top and a diagonal line */
static void draw_bars(volatile u16* picture, u32 width, u32 height)
{
	static const u16 colors[8] = {
		RGB16(31, 31, 31), RGB16(31, 31, 0), RGB16(0, 31, 31), RGB16(0, 31, 0), RGB16(31, 0, 31), RGB16(31, 0, 0), RGB16(0, 0, 31), RGB16(4, 4, 4)
	};
	for(u32 y = 0; y < height; y++) {
		for(u32 x = 0; x < width; x++) {
			picture[y * width + x] = y < 2 || x == y ? RGB16(31, 31, 31) : colors[x * 8 / width];
		}
	}
}

/* ---- Processor ---- */

static u32 test_index = 0;

/* RESULT(1) is the number of wrong results, RESULT(2) the first one */
static void check(u32 value, u32 expected)
{
	test_index++;
	RESULT(0x10 + test_index) = value;
	if(value != expected) {
		if(RESULT(1) == 0) {
			RESULT(2) = test_index;
			RESULT(3) = value;
			RESULT(4) = expected;
		}
		RESULT(1)++;
	}
}

static void check64(u64 value, u32 upper, u32 lower)
{
	check((u32)(value >> 32), upper);
	check((u32)value, lower);
}

/* Instructions with 64-bit registers: "a" and "b" are in $t0 and $t1, the result in $t2 */
#define OP64(a, b, code) \
	({ \
		u64 values[3] = { (a), (b), 0 }; \
		__asm__ volatile( \
			".set push\n.set mips3\n.set gp=64\n.set noreorder\n.set noat\n" \
			"ld $8, 0(%0)\nld $9, 8(%0)\n" code "\nsd $10, 16(%0)\n.set pop" \
			: \
			: "r"(values) \
			: "$8", "$9", "$10", "$11", "hi", "lo", "memory"); \
		values[2]; \
	})

/* Addresses have 64 bits, too: the upper ones are copies of bit 31 */
#define ADDRESS64(address) ((u64)(s64)(s32)(address))

/* Calculations with fractions: the operands are in $f0 and $f2, the result in $f4 */
#define FPU32(a, b, code) \
	({ \
		u32 values[4] = { (a), (b), 0, 0 }; \
		__asm__ volatile( \
			".set push\n.set mips3\n.set hardfloat\n.set fp=64\n.set noreorder\n.set noat\n" \
			"ctc1 $0, $31\nlwc1 $f0, 0(%0)\nlwc1 $f2, 4(%0)\n" code "\nswc1 $f4, 8(%0)\ncfc1 $8, $31\nsw $8, 12(%0)\n.set pop" \
			: \
			: "r"(values) \
			: "$8", "memory"); \
		RESULT(0x0F) = values[3]; \
		values[2]; \
	})

#define FPU64(a, b, code) \
	({ \
		u64 values[3] = { (a), (b), 0 }; \
		__asm__ volatile( \
			".set push\n.set mips3\n.set hardfloat\n.set fp=64\n.set noreorder\n.set noat\n" \
			"ctc1 $0, $31\nldc1 $f0, 0(%0)\nldc1 $f2, 8(%0)\n" code "\nsdc1 $f4, 16(%0)\n.set pop" \
			: \
			: "r"(values) \
			: "memory"); \
		values[2]; \
	})

static void test_processor(void)
{
	const u64 a = 0x0123456789ABCDEFull;
	const u64 b = 0xFEDCBA9876543210ull;

	check64(OP64(a, b, "daddu $10, $8, $9"), 0xFFFFFFFF, 0xFFFFFFFF);
	check64(OP64(a, b, "dsubu $10, $8, $9"), 0x02468ACF, 0x13579BDF);
	check64(OP64(a, b, "addu $10, $9, $9"), 0xFFFFFFFF, 0xECA86420);
	check64(OP64(a, 8, "dsll $10, $8, 12"), 0x3456789A, 0xBCDEF000);
	check64(OP64(b, 36, "dsrav $10, $8, $9"), 0xFFFFFFFF, 0xFFEDCBA9);
	check64(OP64(b, 36, "dsrlv $10, $8, $9"), 0x00000000, 0x0FEDCBA9);
	check64(OP64(a, b, "multu $8, $9\nmfhi $10"), 0x00000000, 0x3FA27837);
	check64(OP64(0x123456789ull, 0x10000001ull, "dmultu $8, $9\nmflo $10"), 0x12345679, 0xB3456789);
	check64(OP64(a, b, "dmultu $8, $9\nmfhi $10"), 0x0121FA00, 0xAD77D742);
	check64(OP64(0xFFFFFFFFFFFFFF00ull, 7, "ddiv $0, $8, $9\nmflo $10"), 0xFFFFFFFF, 0xFFFFFFDC);
	check64(OP64(0xFFFFFFFFFFFFFF00ull, 7, "ddiv $0, $8, $9\nmfhi $10"), 0xFFFFFFFF, 0xFFFFFFFC);
	check64(OP64(0xFFFFFFFFFFFFFF00ull, 7, "ddivu $0, $8, $9\nmflo $10"), 0x24924924, 0x9249246D);
	check64(OP64(a, b, "slt $10, $9, $8"), 0, 1);
	check64(OP64(a, b, "sltu $10, $9, $8"), 0, 0);
	check64(OP64(a, b, "nor $10, $8, $9"), 0, 0);
	check64(OP64(a, b, "li $10, 1\nbeql $8, $9, 1f\nli $10, 2\n1:"), 0, 1);
	check64(OP64(a, b, "li $10, 1\nbnel $8, $9, 1f\nli $10, 2\n1:"), 0, 2);

	/* Parts of values at addresses that aren't a multiple of their size */
	static const u8 bytes[16] __attribute__((aligned(16))) = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F };
	check64(OP64(ADDRESS64(bytes), 0, "move $11, $8\nmove $10, $0\nlwl $10, 1($11)\nlwr $10, 4($11)"), 0, 0x11121314);
	check64(OP64(ADDRESS64(bytes), 0, "move $11, $8\nmove $10, $0\nldl $10, 3($11)\nldr $10, 10($11)"), 0x13141516, 0x1718191A);
	static u8 target[16] __attribute__((aligned(16)));
	OP64(ADDRESS64(target), a, "move $11, $8\nmove $10, $0\nsdl $9, 5($11)\nsdr $9, 12($11)");
	check(*(u32*)(target + 4), 0x00012345);
	check(*(u32*)(target + 8), 0x6789ABCD);
	check(*(u32*)(target + 12), 0xEF000000);
	OP64(ADDRESS64(target), a, "move $11, $8\nmove $10, $0\nswl $9, 2($11)\nswr $9, 5($11)");
	check(*(u32*)target, 0x000089AB);
	check(*(u32*)(target + 4), 0xCDEF2345);

	/* LL and SC */
	static u32 counter = 5;
	u32 success;
	__asm__ volatile(".set push\n.set mips3\n.set noreorder\nll $8, 0(%1)\naddiu $8, $8, 1\nsc $8, 0(%1)\nmove %0, $8\n.set pop" : "=r"(success) : "r"(&counter) : "$8", "memory");
	check(success, 1);
	check(counter, 6);

	/* Fractions: 1.5 and 2.25, 32 bits */
	check(FPU32(0x3FC00000, 0x40100000, "add.s $f4, $f0, $f2"), 0x40700000);
	check(FPU32(0x3FC00000, 0x40100000, "sub.s $f4, $f0, $f2"), 0xBF400000);
	check(FPU32(0x3FC00000, 0x40100000, "mul.s $f4, $f0, $f2"), 0x40580000);
	check(FPU32(0x3FC00000, 0x40100000, "div.s $f4, $f0, $f2"), 0x3F2AAAAB);
	check(FPU32(0x3FC00000, 0x40100000, "sqrt.s $f4, $f2"), 0x3FC00000);
	check(FPU32(0x3FC00000, 0x40100000, "neg.s $f4, $f0"), 0xBFC00000);
	check(FPU32(0x3FC00000, 0xC0100000, "abs.s $f4, $f2"), 0x40100000);
	check(FPU32(0x3FC00000, 0xC0100000, "trunc.w.s $f4, $f2"), 0xFFFFFFFE);
	check(FPU32(0x3FC00000, 0xC0100000, "floor.w.s $f4, $f2"), 0xFFFFFFFD);
	check(FPU32(0x3FC00000, 0x40100000, "round.w.s $f4, $f0"), 2);
	check(FPU32(0x3FC00000, 0x40100000, "ceil.w.s $f4, $f2"), 3);
	check(FPU32(1234567, 0, "cvt.s.w $f4, $f0"), 0x4996B438);
	check(FPU32(0x3F800000, 0, "div.s $f4, $f0, $f2"), 0x7F800000);
	check(RESULT(0x0F), 0x00008020); /* Division by zero */
	check(FPU32(0x3FC00000, 0x40100000, "c.lt.s $f0, $f2\nnop\nbc1t 1f\nmov.s $f4, $f0\nmov.s $f4, $f2\n1:"), 0x3FC00000);
	check(FPU32(0x3FC00000, 0x40100000, "c.lt.s $f2, $f0\nnop\nbc1t 1f\nmov.s $f4, $f0\nmov.s $f4, $f2\n1:"), 0x40100000);
	/* 64 bits: 1.5 and -3.0 */
	check64(FPU64(0x3FF8000000000000ull, 0xC008000000000000ull, "add.d $f4, $f0, $f2"), 0xBFF80000, 0);
	check64(FPU64(0x3FF8000000000000ull, 0xC008000000000000ull, "mul.d $f4, $f0, $f2"), 0xC0120000, 0);
	check64(FPU64(0x3FF8000000000000ull, 0xC008000000000000ull, "div.d $f4, $f0, $f2"), 0xBFE00000, 0);
	check64(FPU64(0x4000000000000000ull, 0, "sqrt.d $f4, $f0"), 0x3FF6A09E, 0x667F3BCD);
	check64(FPU64(0x4000000000000000ull, 0xC008000000000000ull, "cvt.l.d $f4, $f2"), 0xFFFFFFFF, 0xFFFFFFFD);
	check64(FPU64(123456789012ull, 0, "cvt.d.l $f4, $f0"), 0x423CBE99, 0x1A140000);

	/* Exceptions: they continue after the instruction */
	exception_count = 0;
	__asm__ volatile("syscall");
	check(exception_cause & 0x7C, 8 << 2);
	__asm__ volatile("break");
	check(exception_cause & 0x7C, 9 << 2);
	__asm__ volatile(".set push\n.set noreorder\nlui $8, 0x7FFF\nadd $8, $8, $8\n.set pop" : : : "$8");
	check(exception_cause & 0x7C, 12 << 2);
	__asm__ volatile(".set push\n.set noreorder\nlw $8, 1(%0)\n.set pop" : : "r"(target) : "$8");
	check(exception_cause & 0x7C, 4 << 2);
	__asm__ volatile(".set push\n.set noreorder\nlw $8, 0(%0)\n.set pop" : : "r"(0x00400000) : "$8");
	check(exception_cause & 0x7C, 2 << 2);
	check(exception_count, 5);

	/* An entry of the TLB: $00400000 -> $00200000 */
	REG32(0xA0200010) = 0x12345678;
	REG32(0xA0201010) = 0x9ABCDEF0;
	__asm__ volatile(
		".set push\n.set noreorder\nmtc0 $0, $0\nmtc0 %0, $10\nmtc0 %1, $2\nmtc0 %2, $3\nmtc0 $0, $5\nnop\ntlbwi\nnop\nnop\nnop\n.set pop"
		:
		: "r"(0x00400000), "r"((0x00200000 >> 6) | 0x17), "r"((0x00201000 >> 6) | 0x17));
	check(REG32(0x00400010), 0x12345678);
	check(REG32(0x00401010), 0x9ABCDEF0);
	REG32(0x00400014) = 0x55AA55AA;
	check(REG32(0xA0200014), 0x55AA55AA);

	/* The timer's interrupt */
	u32 start;
	__asm__ volatile(".set push\n.set noreorder\nmfc0 %0, $9\naddiu $8, %0, 2000\nmtc0 $8, $11\nli $8, 0x34008001\nmtc0 $8, $12\nnop\nnop\n.set pop" : "=r"(start) : : "$8");
	exception_count = 0;
	while(exception_count == 0) {
	}
	__asm__ volatile(".set push\n.set noreorder\nli $8, 0x34000000\nmtc0 $8, $12\nnop\nnop\n.set pop" : : : "$8");
	check(exception_cause & 0x807C, 0x8000);

	draw_bars(FRAMEBUFFER, 320, 240);
	fill16(FRAMEBUFFER + 320 * 100, 320 * 40, RESULT(1) ? RGB16(31, 0, 0) : RGB16(0, 31, 0));
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	RESULT(0) = test_index;
	while(1) {
		wait_vblank();
		RESULT(5)++;
	}
}

/* ---- Picture: the processor draws it ---- */

static void test_video(void)
{
	volatile u32* picture32 = (volatile u32*)0xA0200000;
	RESULT(0) = 0;
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	while(1) {
		/* n64-check selects the mode */
		u32 mode = RESULT(1);
		switch(mode) {
			default:
			case 0:
				draw_bars(FRAMEBUFFER, 320, 240);
				set_video_mode(2, FRAMEBUFFER, 320, 0);
				break;
			case 1:
				for(u32 i = 0; i < 320 * 240; i++) {
					picture32[i] = ((i % 320) * 255 / 319) << 24 | ((i / 320) * 255 / 239) << 16 | 0x40FF;
				}
				set_video_mode(3, (void*)picture32, 320, 0);
				break;
			case 2:
				draw_bars(FRAMEBUFFER, 640, 480);
				set_video_mode(2, FRAMEBUFFER, 640, 1);
				break;
			case 3:
				draw_bars(FRAMEBUFFER, 640, 240);
				set_video_mode(2, FRAMEBUFFER, 640, 0);
				break;
			case 4:
				VI_CONTROL = 0;
				break;
		}
		RESULT(0) = mode + 1;
		while(RESULT(1) == mode) {
			if(mode == 4) {
				continue; /* The video chip is off: it doesn't count the lines */
			}
			wait_vblank();
			if(mode == 2) {
				/* One half of the lines at a time */
				VI_ORIGIN = PHYSICAL(FRAMEBUFFER) + ((VI_V_CURRENT & 1) ? 640 * 2 : 0);
			}
			RESULT(2)++;
		}
	}
}

/* ---- Graphics chip (RDP) ---- */

static u64 commands[256] __attribute__((aligned(16)));
static u32 command_count;

static void command(u32 upper, u32 lower)
{
	commands[command_count++] = ((u64)upper << 32) | lower;
}

static void run_commands(void)
{
	command(0x29000000, 0); /* Sync full */
	cache_write(commands, command_count * 8);
	DPC_STATUS = 1; /* The commands are in the RAM */
	DPC_START = PHYSICAL(commands);
	DPC_END = PHYSICAL(commands) + command_count * 8;
	while(!(MI_INTERRUPT & 0x20)) {
	}
	MI_MODE = 0x800; /* The RDP's interrupt is done */
	command_count = 0;
}

static s32 divide(s32 a, s32 b)
{
	/* 16.16 */
	return b == 0 ? 0 : (s32)(((s64)a << 16) / b);
}

typedef struct
{
	s32 x, y; /* pixels */
	s32 r, g, b;
	s32 z; /* 0 to $7FFF */
} Vertex;

/* A triangle with a color at each corner, and a depth */
static void draw_triangle(const Vertex* v0, const Vertex* v1, const Vertex* v2)
{
	const Vertex* v[3] = { v0, v1, v2 };
	for(int i = 0; i < 2; i++) {
		for(int j = 0; j < 2 - i; j++) {
			if(v[j]->y > v[j + 1]->y) {
				const Vertex* other = v[j];
				v[j] = v[j + 1];
				v[j + 1] = other;
			}
		}
	}
	const Vertex *h = v[0], *m = v[1], *l = v[2];
	const s32 hx = m->x - h->x, hy = m->y - h->y, mx = l->x - h->x, my = l->y - h->y;
	const s32 area = hx * my - hy * mx;
	const u32 is_right = area < 0; /* The longest side is at the left: the others are at its right */
	const s32 slope_h = divide(mx, my), slope_m = divide(hx, hy), slope_l = divide(l->x - m->x, l->y - m->y);

	command(0x0D000000 | (is_right ? 0 : 0x00800000) | ((l->y << 2) & 0x3FFF), ((u32)((m->y << 2) & 0x3FFF) << 16) | ((h->y << 2) & 0x3FFF));
	command((u32)m->x << 16, (u32)slope_l);
	command((u32)h->x << 16, (u32)slope_h);
	command((u32)h->x << 16, (u32)slope_m);

	/* Colors and depth: value at the first corner, change for each pixel, along the longest side, and for each line */
	s32 value[4], dx[4], dy[4], de[4];
	for(int i = 0; i < 4; i++) {
		const s32* ch = i == 3 ? &h->z : &h->r + i;
		const s32* cm = i == 3 ? &m->z : &m->r + i;
		const s32* cl = i == 3 ? &l->z : &l->r + i;
		const s32 a1 = *cm - *ch, a2 = *cl - *ch;
		value[i] = *ch << 16;
		dx[i] = area ? (s32)(((s64)(a1 * my - a2 * hy) << 16) / area) : 0;
		dy[i] = area ? (s32)(((s64)(a2 * hx - a1 * mx) << 16) / area) : 0;
		de[i] = dy[i] + (s32)(((s64)dx[i] * slope_h) >> 16);
	}
#define UPPER(a, b) (((a) & 0xFFFF0000) | (((u32)(b) >> 16) & 0xFFFF))
#define LOWER(a, b) (((u32)(a) << 16) | ((b) & 0xFFFF))
	command(UPPER(value[0], value[1]), UPPER(value[2], 255 << 16));
	command(UPPER(dx[0], dx[1]), UPPER(dx[2], 0));
	command(LOWER(value[0], value[1]), LOWER(value[2], 0));
	command(LOWER(dx[0], dx[1]), LOWER(dx[2], 0));
	command(UPPER(de[0], de[1]), UPPER(de[2], 0));
	command(UPPER(dy[0], dy[1]), UPPER(dy[2], 0));
	command(LOWER(de[0], de[1]), LOWER(de[2], 0));
	command(LOWER(dy[0], dy[1]), LOWER(dy[2], 0));
	command((u32)value[3], (u32)dx[3]);
	command((u32)de[3], (u32)dy[3]);
}

#define DEPTH_BUFFER 0x00180000

static void fill_rectangle(u32 x0, u32 y0, u32 x1, u32 y1)
{
	command(0x36000000 | (x1 << 14) | (y1 << 2), (x0 << 14) | (y0 << 2));
}

static void set_color_image(u32 address)
{
	command(0x3F000000 | (2 << 19) | 319, address);
}

static void draw_scene(u32 frame)
{
	static u16 texture[16 * 16] __attribute__((aligned(16)));
	for(u32 i = 0; i < 256; i++) {
		texture[i] = (i / 16 / 4 + i % 16 / 4) & 1 ? RGB16(31, 24, 0) : RGB16(4, 0, 20);
	}
	cache_write(texture, sizeof(texture));

	command(0x27000000, 0);
	command(0x2D000000, (320 << 14) | (240 << 2));
	command(0x2F300000, 0); /* Fill mode */
	set_color_image(DEPTH_BUFFER);
	command(0x37000000, 0xFFFCFFFC);
	fill_rectangle(0, 0, 319, 239);
	command(0x27000000, 0);
	set_color_image(PHYSICAL(FRAMEBUFFER));
	command(0x37000000, (u32)RGB16(2, 6, 12) << 16 | RGB16(2, 6, 12));
	fill_rectangle(0, 0, 319, 239);
	command(0x27000000, 0);
	command(0x37000000, (u32)RGB16(0, 20, 8) << 16 | RGB16(0, 20, 8));
	fill_rectangle(20, 180, 299, 219);

	/* Two triangles that cross each other */
	command(0x27000000, 0);
	command(0x3E000000, DEPTH_BUFFER);
	command(0x2F000C00, 0x00000030); /* 1 pixel in each clock, with the depth */
	command(0x3C000000 | (8 << 20) | (16 << 15) | (7 << 12) | (7 << 9) | (8 << 5) | 16, (8u << 28) | (8 << 24) | (7 << 21) | (7 << 18) | (4 << 15) | (7 << 12) | (4 << 9) | (4 << 6) | (7 << 3) | 4);
	const s32 move = (s32)(frame % 64) - 32;
	const Vertex a[3] = { { 60, 20, 255, 0, 0, 0x1000 }, { 260, 60, 255, 255, 0, 0x7000 }, { 90, 160, 255, 0, 255, 0x3000 } };
	const Vertex b[3] = { { 240 + move, 15, 0, 0, 255, 0x1000 }, { 50, 110, 0, 255, 255, 0x7000 }, { 250, 170, 0, 255, 0, 0x2000 } };
	draw_triangle(&a[0], &a[1], &a[2]);
	draw_triangle(&b[0], &b[1], &b[2]);

	/* A rectangle with a texture, 2 times as big */
	command(0x27000000, 0);
	command(0x2F000C00, 0);
	command(0x3C000000 | (8 << 20) | (16 << 15) | (7 << 12) | (7 << 9) | (8 << 5) | 16, (8u << 28) | (8 << 24) | (7 << 21) | (7 << 18) | (1 << 15) | (7 << 12) | (1 << 9) | (1 << 6) | (7 << 3) | 1);
	command(0x3D000000 | (2 << 19) | 15, PHYSICAL(texture));
	command(0x35000000 | (2 << 19) | (4 << 9), 7 << 24);
	command(0x34000000, (7u << 24) | (15 << 14) | (15 << 2));
	command(0x28000000, 0);
	command(0x35000000 | (2 << 19) | (4 << 9), (4 << 14) | (4 << 4));
	command(0x32000000, (15 << 14) | (15 << 2));
	command(0x24000000 | (180 << 14) | (212 << 2), (116 << 14) | (188 << 2));
	command(0, (512 << 16) | 512);

	/* Another one: the fraction of the mipmaps (255 without mipmaps) says how much of it can be seen */
	command(0x27000000, 0);
	command(0x2F000C00, 0x00404040);
	command(0x3C000000 | (8 << 20) | (16 << 15) | (7 << 12) | (7 << 9) | (6 << 5) | 1, (8u << 28) | (15 << 24) | (1 << 21) | (0 << 18) | (7 << 15) | (7 << 12) | (7 << 9) | (7 << 6) | (7 << 3) | 7);
	command(0x24000000 | (260 << 14) | (212 << 2), (228 << 14) | (188 << 2));
	command(0, (512 << 16) | 512);
	run_commands();
}

static void test_graphics(void)
{
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	RESULT(1) = 1;
	while(1) {
		draw_scene(RESULT(2));
		RESULT(0)++;
		wait_vblank();
		RESULT(2) += RESULT(1);
	}
}

/* ---- RSP: calculates with vectors (rsp.s), then copies the results to the RAM ---- */

extern const u32 rsp_program[];
extern const u32 rsp_program_end[];
extern const u32 rsp_data[];
extern const u32 rsp_data_end[];
extern const u32 rsp_commands_program[];
extern const u32 rsp_commands_program_end[];

static void run_rsp(const void* program, u32 program_size, const void* data, u32 data_size, u32 status)
{
	while(!(SP_STATUS & 1)) {
	}
	volatile u32* imem = (volatile u32*)IMEM;
	volatile u32* dmem = (volatile u32*)DMEM;
	for(u32 i = 0; i < program_size / 4; i++) {
		imem[i] = ((const u32*)program)[i];
	}
	for(u32 i = 0; i < data_size / 4; i++) {
		dmem[i] = ((const u32*)data)[i];
	}
	SP_PC = 0;
	SP_STATUS = 0x0000000C | 1 | status; /* No interrupt, not stopped */
}

/* The RSP sends a picture to the graphics chip. The RSP is done first: the graphics chip still has to draw then. Games wait for both, and only
   expect this order. */
static void test_order(void)
{
	command(0x27000000, 0);
	command(0x2D000000, (320 << 14) | (240 << 2));
	command(0x2F300000, 0); /* Fill mode */
	set_color_image(0x001C0000);
	command(0x37000000, RESULT(0) * 0x01010101);
	fill_rectangle(0, 0, 319, 239);
	command(0x29000000, 0); /* Sync full: an interrupt at the end */
	cache_write(commands, command_count * 8);
	*(volatile u32*)(DMEM + 0xF4) = PHYSICAL(commands);
	*(volatile u32*)(DMEM + 0xF8) = PHYSICAL(commands) + command_count * 8;
	command_count = 0;
	run_rsp(rsp_commands_program, (u32)rsp_commands_program_end - (u32)rsp_commands_program, 0, 0, 0x100); /* With an interrupt at its end */

	u32 interrupts, start, now;
	do {
		interrupts = MI_INTERRUPT & 0x21;
	} while(!interrupts);
	RESULT(interrupts == 1 ? 0x70 : 0x71)++;
	__asm__ volatile("mfc0 %0, $9" : "=r"(start));
	while(!(MI_INTERRUPT & 0x20)) {
	}
	__asm__ volatile("mfc0 %0, $9" : "=r"(now));
	RESULT(0x72) = now - start;
	while(!(MI_INTERRUPT & 1)) {
	}
	MI_MODE = 0x800; /* The RDP's interrupt is done */
	SP_STATUS = 0x80 | 8 | 4; /* The RSP's too. No other ones, and forget the break. */
}

static void test_rsp(void)
{
	static u32 output[64] __attribute__((aligned(16)));
	static u32 copies[4 * 64] __attribute__((aligned(16)));
	draw_bars(FRAMEBUFFER, 320, 240);
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	while(1) {
		for(u32 i = 0; i < 4 * 64; i++) {
			copies[i] = 0;
		}
		cache_write(copies, sizeof(copies));
		*(volatile u32*)(DMEM + 0xF0) = PHYSICAL(copies); /* Where the program copies its results */
		run_rsp(rsp_program, (u32)rsp_program_end - (u32)rsp_program, rsp_data, (u32)rsp_data_end - (u32)rsp_data, 0);
		while(!(SP_STATUS & 2)) { /* The program is at its end (break) */
		}
		SP_STATUS = 4; /* Forget the break */

		/* The results are at $100 in the data memory */
		cache_forget(output, sizeof(output));
		SP_MEM_ADDR = 0x100;
		SP_DRAM_ADDR = PHYSICAL(output);
		SP_WR_LEN = sizeof(output) - 1;
		sp_dma_wait();
		for(u32 i = 0; i < 64; i++) {
			RESULT(0x10 + i) = output[i];
		}
		/* The first number of each line of the 4 copies */
		cache_forget(copies, sizeof(copies));
		for(u32 i = 0; i < 32; i++) {
			RESULT(0x50 + i) = copies[i * 8];
		}
		test_order();
		RESULT(0)++;
		wait_vblank();
	}
}

/* ---- Sound: two tones, with another rate for the second one ---- */

static void test_sound(void)
{
	static s16 samples[2][2048] __attribute__((aligned(16)));
	draw_bars(FRAMEBUFFER, 320, 240);
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	const u32 clock = is_pal() ? 49656530 : 48681812;
	u32 rate = 32000;
	AI_DACRATE = clock / rate - 1;
	AI_BITRATE = 15;
	AI_CONTROL = 1;
	u32 position = 0;
	while(1) {
		for(u32 block = 0; block < 2; block++) {
			while(AI_STATUS & 0x80000000) {
			}
			if(RESULT(0) == 64) {
				rate = 22050;
				AI_DACRATE = clock / rate - 1;
			}
			for(u32 i = 0; i < 512; i++, position++) {
				/* Left: a triangle wave, right: a square wave */
				u32 phase = position & 127;
				samples[block][i * 2] = (s16)((phase < 64 ? phase : 127 - phase) * 400 - 12800);
				samples[block][i * 2 + 1] = position & 32 ? 6000 : -6000;
			}
			cache_write(samples[block], 2048);
			AI_DRAM_ADDR = PHYSICAL(samples[block]);
			AI_LENGTH = 2048;
			RESULT(0)++;
		}
	}
}

/* ---- Controllers ---- */

static u8 pif_data[64] __attribute__((aligned(16)));

static void run_pif(void)
{
	cache_write(pif_data, 64);
	si_wait();
	SI_DRAM_ADDR = PHYSICAL(pif_data);
	SI_PIF_WR64 = PIF_RAM;
	si_wait();
	cache_forget(pif_data, 64);
	SI_DRAM_ADDR = PHYSICAL(pif_data);
	SI_PIF_RD64 = PIF_RAM;
	si_wait();
}

static void clear_pif(void)
{
	for(u32 i = 0; i < 64; i++) {
		pif_data[i] = 0;
	}
}

/* All the controllers: command 0 = type, 1 = buttons. Results: 2 words for each controller (the size byte has the errors). */
static void read_controllers(u32 command, u32 answer_size, u32 result)
{
	clear_pif();
	u8* p = pif_data;
	for(u32 i = 0; i < 4; i++) {
		*p++ = 1;
		*p++ = (u8)answer_size;
		*p++ = (u8)command;
		for(u32 j = 0; j < answer_size; j++) {
			*p++ = 0xFF;
		}
	}
	*p = 0xFE;
	pif_data[63] = 1;
	run_pif();
	p = pif_data;
	for(u32 i = 0; i < 4; i++) {
		u32 value = 0;
		for(u32 j = 0; j < answer_size; j++) {
			value = value << 8 | p[3 + j];
		}
		RESULT(result + i * 2) = p[1];
		RESULT(result + i * 2 + 1) = value;
		p += 3 + answer_size;
	}
}

static u32 get_address_crc(u32 address)
{
	u32 crc = 0;
	for(int i = 15; i >= 0; i--) {
		u32 bit = crc & 0x10;
		crc = (crc << 1) | ((i >= 5 && (address & (1u << i))) ? 1 : 0);
		if(bit) {
			crc ^= 0x15;
		}
	}
	return crc & 0x1F;
}

/* An accessory: 32 bytes at once. Returns the checksum of the data that the accessory gives. */
static u32 use_accessory(u32 controller, u32 address, u8* data, int is_write)
{
	clear_pif();
	u8* p = pif_data + controller;
	p[0] = is_write ? 35 : 3;
	p[1] = is_write ? 1 : 33;
	p[2] = is_write ? 3 : 2;
	address |= get_address_crc(address);
	p[3] = (u8)(address >> 8);
	p[4] = (u8)address;
	if(is_write) {
		copy(p + 5, data, 32);
	}
	p[38] = 0xFE;
	pif_data[63] = 1;
	run_pif();
	if(is_write) {
		return p[37];
	}
	copy(data, p + 5, 32);
	return p[37];
}

static void test_input(void)
{
	u8 data[32] __attribute__((aligned(8)));
	fill16(FRAMEBUFFER, 320 * 240, RGB16(4, 4, 4));
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	while(1) {
		read_controllers(0, 3, 0x10);
		read_controllers(1, 4, 0x20);

		/* n64-check asks for something with RESULT(1): 1 = find the accessory, 2 = vibration, 3 = no vibration, 4 = write to the Controller
			Pak, 5 = read it. RESULT(2) is the controller. */
		const u32 order = RESULT(1);
		const u32 controller = RESULT(2);
		if(order == 1) {
			for(u32 i = 0; i < 32; i++) {
				data[i] = 0x80;
			}
			RESULT(4) = use_accessory(controller, 0x8000, data, 1);
			RESULT(5) = use_accessory(controller, 0x8000, data, 0);
			RESULT(6) = data[31];
		} else if(order == 2 || order == 3) {
			for(u32 i = 0; i < 32; i++) {
				data[i] = order == 2;
			}
			RESULT(4) = use_accessory(controller, 0xC000, data, 1);
		} else if(order == 4) {
			for(u32 i = 0; i < 32; i++) {
				data[i] = (u8)(i * 7 + controller + 1);
			}
			RESULT(4) = use_accessory(controller, 0x1240, data, 1);
		} else if(order == 5) {
			RESULT(4) = use_accessory(controller, 0x1240, data, 0);
			RESULT(5) = *(u32*)data;
			RESULT(6) = *(u32*)(data + 28);
		}
		if(order) {
			RESULT(1) = 0;
		}

		/* The buttons as colors */
		for(u32 i = 0; i < 4; i++) {
			fill16(FRAMEBUFFER + 320 * (10 + i * 50), 320 * 40, (u16)(RESULT(0x21 + i * 2) >> 16 | 1));
		}
		RESULT(0)++;
		wait_vblank();
	}
}

/* ---- Saves: the header of the cartridge says which type it has ---- */

static u32 use_eeprom(u32 command, u32 block, u8* data, u32 send_size, u32 answer_size)
{
	clear_pif();
	u8* p = pif_data + 4;
	p[0] = (u8)send_size;
	p[1] = (u8)answer_size;
	p[2] = (u8)command;
	p[3] = (u8)block;
	if(command == 5) {
		copy(p + 4, data, 8);
	}
	p[2 + send_size + answer_size] = 0xFE;
	pif_data[63] = 1;
	run_pif();
	u32 result = (u32)p[2 + send_size] << 8 | p[3 + send_size];
	if(command == 4) {
		copy(data, p + 2 + send_size, 8);
	}
	return p[1] & 0xC0 ? 0xFFFFFFFF : result;
}

static void pi_copy(u32 cart_address, void* data, u32 size, int is_write)
{
	pi_wait();
	if(is_write) {
		cache_write(data, size);
	} else {
		cache_forget(data, size);
	}
	PI_DRAM_ADDR = PHYSICAL(data);
	PI_CART_ADDR = PHYSICAL(cart_address);
	if(is_write) {
		PI_RD_LEN = size - 1;
	} else {
		PI_WR_LEN = size - 1;
	}
	pi_wait();
	PI_STATUS = 2;
}

static void wait_ms(u32 ms)
{
	u32 start;
	u32 now;
	__asm__ volatile("mfc0 %0, $9" : "=r"(start));
	do {
		__asm__ volatile("mfc0 %0, $9" : "=r"(now));
	} while(now - start < ms * 46875);
}

static void flash_command(u32 value)
{
	pi_wait();
	REG32(SAVE_MEMORY + 0x10000) = value;
	pi_wait();
}

static void test_saves(void)
{
	static u8 data[512] __attribute__((aligned(16)));
	draw_bars(FRAMEBUFFER, 320, 240);
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	const u32 type = (REG32(CARTRIDGE + 0x3C) >> 4) & 15;
	RESULT(1) = type;
	PI_DOM2_LATCH = 5;
	PI_DOM2_PULSE = 12;
	PI_DOM2_PAGE = 13;
	PI_DOM2_RELEASE = 2;

	/* What is already there, then new values */
	if(type == 1 || type == 2) {
		const u32 last = type == 1 ? 63 : 255;
		RESULT(2) = use_eeprom(0, 0, data, 1, 3);
		use_eeprom(4, last, data, 2, 8);
		RESULT(3) = *(u32*)data;
		RESULT(4) = *(u32*)(data + 4);
		for(u32 block = 0; block <= last; block++) {
			for(u32 i = 0; i < 8; i++) {
				data[i] = (u8)(block * 8 + i);
			}
			use_eeprom(5, block, data, 10, 1);
			wait_ms(16); /* The memory needs 15 ms to write */
		}
		use_eeprom(4, last, data, 2, 8);
		RESULT(5) = *(u32*)data;
		RESULT(6) = *(u32*)(data + 4);
	} else if(type == 3 || type == 6) {
		const u32 position = (type == 3 ? 0 : 0xC0000) + 0x7E00; /* 128 KB: 4 parts of 32 KB, every 256 KB */
		pi_copy(SAVE_MEMORY + position, data, 512, 0);
		RESULT(3) = *(u32*)data;
		RESULT(4) = *(u32*)(data + 508);
		for(u32 i = 0; i < 512; i++) {
			data[i] = (u8)(i * 3 + 1);
		}
		pi_copy(SAVE_MEMORY + position, data, 512, 1);
		for(u32 i = 0; i < 512; i++) {
			data[i] = 0;
		}
		pi_copy(SAVE_MEMORY + position, data, 512, 0);
		RESULT(5) = *(u32*)data;
		RESULT(6) = *(u32*)(data + 508);
	} else if(type == 5) {
		const u32 page = 128 * 3; /* In the 4th sector (16 KB) */
		flash_command(0xE1000000); /* Status: type of the chip */
		pi_copy(SAVE_MEMORY, data, 8, 0);
		RESULT(2) = *(u32*)(data + 4);
		flash_command(0xF0000000); /* Read */
		pi_copy(SAVE_MEMORY + page * 64 * (RESULT(2) == 0x00C2001E ? 1 : 2), data, 128, 0);
		RESULT(3) = *(u32*)data;
		RESULT(4) = *(u32*)(data + 124);
		flash_command(0x4B000000 | page); /* Erase a sector */
		flash_command(0x78000000);
		wait_ms(400);
		flash_command(0xE1000000);
		flash_command(0xF0000000);
		pi_copy(SAVE_MEMORY + page * 64 * (RESULT(2) == 0x00C2001E ? 1 : 2), data, 128, 0);
		RESULT(7) = *(u32*)data;
		for(u32 i = 0; i < 128; i++) {
			data[i] = (u8)(i * 5 + 3);
		}
		flash_command(0xB4000000); /* Write a page */
		pi_copy(SAVE_MEMORY, data, 128, 1);
		flash_command(0xA5000000 | page);
		wait_ms(5);
		flash_command(0xE1000000);
		flash_command(0xF0000000);
		for(u32 i = 0; i < 128; i++) {
			data[i] = 0;
		}
		pi_copy(SAVE_MEMORY + page * 64 * (RESULT(2) == 0x00C2001E ? 1 : 2), data, 128, 0);
		RESULT(5) = *(u32*)data;
		RESULT(6) = *(u32*)(data + 124);
	}
	RESULT(0) = 1;
	while(1) {
		wait_vblank();
	}
}

/* ---- Every kind of write to the memory: frozen bytes must keep their value ---- */

#define WRITE_TARGET 0x00310000

static void test_writes(void)
{
	static u8 source[256] __attribute__((aligned(16)));
	draw_bars(FRAMEBUFFER, 320, 240);
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	volatile u8* target = (volatile u8*)CACHED(WRITE_TARGET);
	volatile u8* direct = (volatile u8*)UNCACHED(WRITE_TARGET);
	/* The same memory with an entry of the TLB ($00400000) */
	__asm__ volatile(
		".set push\n.set noreorder\nmtc0 $0, $0\nmtc0 %0, $10\nmtc0 %1, $2\nmtc0 %2, $3\nmtc0 $0, $5\nnop\ntlbwi\nnop\nnop\nnop\n.set pop"
		:
		: "r"(0x00400000), "r"((WRITE_TARGET >> 6) | 0x1F), "r"(((WRITE_TARGET + 0x1000) >> 6) | 0x1F));
	volatile u8* mapped = (volatile u8*)0x00400000;

	u32 value = 1;
	while(1) {
		value = value * 0x41C64E6D + 12345;
		const u32 v = value >> 8;
		/* 32 bytes for each kind of write */
		for(u32 i = 0; i < 32; i++) {
			target[i] = (u8)(v + i);
			mapped[0x20 + i] = (u8)(v + i);
		}
		for(u32 i = 0; i < 32; i += 2) {
			*(volatile u16*)(target + 0x40 + i) = (u16)(v + i);
			*(volatile u16*)(direct + 0x60 + i) = (u16)(v + i);
		}
		for(u32 i = 0; i < 32; i += 4) {
			*(volatile u32*)(target + 0x80 + i) = value + i;
			*(volatile u32*)(direct + 0xA0 + i) = value + i;
		}
		__asm__ volatile(
			".set push\n.set mips3\n.set gp=64\n.set hardfloat\n.set fp=64\n.set noreorder\n"
			"dsll32 $8, %1, 0\ndsll32 $9, %1, 0\ndsrl32 $9, $9, 0\nor $8, $8, $9\n"
			"sd $8, 0xC0(%0)\nsd $8, 0xC8(%0)\nsd $8, 0xE0(%2)\nsd $8, 0xE8(%2)\n"
			"swl %1, 0x101(%0)\nswr %1, 0x106(%0)\nsdl $8, 0x10B(%0)\nsdr $8, 0x114(%0)\n"
			"mtc1 %1, $f0\nswc1 $f0, 0x120(%0)\nswc1 $f0, 0x130(%2)\ndmtc1 $8, $f2\nsdc1 $f2, 0x140(%0)\nsdc1 $f2, 0x150(%2)\n"
			"ll $8, 0x160(%0)\nmove $8, %1\nsc $8, 0x160(%0)\n.set pop"
			:
			: "r"(target), "r"(value), "r"(direct)
			: "$8", "$9", "memory");

		/* Copies by the other parts of the console */
		for(u32 i = 0; i < 256; i++) {
			source[i] = (u8)(v * 3 + i);
		}
		cache_write(source, 256);
		cache_write((void*)(WRITE_TARGET | 0x80000000), 0x800);
		SP_MEM_ADDR = 0x800;
		SP_DRAM_ADDR = PHYSICAL(source);
		SP_RD_LEN = 63;
		sp_dma_wait();
		SP_MEM_ADDR = 0x800;
		SP_DRAM_ADDR = WRITE_TARGET + 0x180;
		SP_WR_LEN = 63;
		sp_dma_wait();
		pi_copy(CARTRIDGE + 0x101000 + (v & 0xFFE), (void*)CACHED(WRITE_TARGET + 0x200), 64, 0);
		clear_pif();
		pif_data[0] = (u8)v;
		cache_write(pif_data, 64);
		si_wait();
		SI_DRAM_ADDR = PHYSICAL(pif_data);
		SI_PIF_WR64 = PIF_RAM;
		si_wait();
		SI_DRAM_ADDR = WRITE_TARGET + 0x240;
		SI_PIF_RD64 = PIF_RAM;
		si_wait();

		/* The graphics chip */
		command(0x27000000, 0);
		command(0x2D000000, (16 << 14) | (16 << 2));
		command(0x2F300000, 0);
		command(0x3F000000 | (2 << 19) | 15, WRITE_TARGET + 0x280);
		command(0x37000000, value);
		fill_rectangle(0, 0, 15, 7);
		run_commands();

		/* The RSP's memories */
		*(volatile u32*)(DMEM + 0x10) = value;
		*(volatile u32*)(IMEM + 0x10) = value;
		RESULT(0)++;
		wait_vblank();
	}
}

/* ---- Known values for the memory viewer, and a program that changes some of them ---- */

static void test_memory(void)
{
	draw_bars(FRAMEBUFFER, 320, 240);
	set_video_mode(2, FRAMEBUFFER, 320, 0);
	volatile u32* numbers = (volatile u32*)CACHED(0x00320000);
	for(u32 i = 0; i < 64; i++) {
		numbers[i] = 0x01020304 * (i + 1);
	}
	*(volatile u32*)(DMEM + 0x40) = 0xAABBCCDD;
	*(volatile u32*)(IMEM + 0x80) = 0x11223344;
	while(1) {
		/* Only in the processor's cache: the debugger must see it */
		numbers[0]++;
		RESULT(3) = *(volatile u16*)CACHED(0x00320100);
		RESULT(0)++;
		wait_vblank();
	}
}

void main(void)
{
	for(u32 i = 0; i < 0x200; i++) {
		RESULT(i) = 0;
	}
	PI_STATUS = 3;
	MI_MASK = 0x555; /* No interrupts */
	si_wait();
	REG32(0xBFC007FC) = 8; /* The start is done: without this, the PIF stops the processor after 5 seconds */
	si_wait();
	switch(TEST) {
		case TEST_PROCESSOR: test_processor(); break;
		case TEST_VIDEO: test_video(); break;
		case TEST_GRAPHICS: test_graphics(); break;
		case TEST_RSP: test_rsp(); break;
		case TEST_SOUND: test_sound(); break;
		case TEST_INPUT: test_input(); break;
		case TEST_SAVES: test_saves(); break;
		case TEST_WRITES: test_writes(); break;
		case TEST_MEMORY: test_memory(); break;
	}
}
