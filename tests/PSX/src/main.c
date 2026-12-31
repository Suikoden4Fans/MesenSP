/* Test programs for the PlayStation's core: ../build.py makes one file for each value of TEST */
#include "psx.h"

static u32 random_state = 0x12345678;

static u32 next_random(void)
{
	random_state ^= random_state << 13;
	random_state ^= random_state >> 17;
	random_state ^= random_state << 5;
	return random_state;
}

/* A quarter of a sine wave, 4096 = 1 */
static const s16 sine_table[65] = {
	0, 101, 201, 301, 401, 501, 601, 700, 799, 897, 995, 1092, 1189, 1285, 1380, 1474, 1567, 1660, 1751, 1842, 1931, 2019, 2106, 2191, 2276, 2359, 2440, 2520, 2598, 2675, 2751, 2824, 2896,
	2967, 3035, 3102, 3166, 3229, 3290, 3349, 3406, 3461, 3513, 3564, 3612, 3659, 3703, 3745, 3784, 3822, 3857, 3889, 3920, 3948, 3973, 3996, 4017, 4036, 4052, 4065, 4076, 4085, 4091, 4095, 4096
};

/* angle: 256 = a complete turn */
static s32 sine(u32 angle)
{
	angle &= 255;
	if(angle < 64) {
		return sine_table[angle];
	} else if(angle < 128) {
		return sine_table[128 - angle];
	} else if(angle < 192) {
		return -sine_table[angle - 128];
	}
	return -sine_table[256 - angle];
}

/* ---- Graphics ---- */

/* First word of a command */
static void gp0(u32 value)
{
	while(!(GPU_STAT & (1 << 26))) {
	}
	GPU_GP0 = value;
}

/* The next words of a command */
static void arg(u32 value) { GPU_GP0 = value; }

/* mode: GP1(08h). 0: 256x240, 1: 320x240, 2: 512, 3: 640, $40: 368, $10: 24 bits for each pixel, $24: interlaced, 480 lines */
static void set_video_mode(u32 mode, int x, int y)
{
	u32 height = mode & 8 ? 256 : 240; /* 8: PAL */
	u32 left = 0x260;
	u32 top = mode & 8 ? 35 : 16;
	GPU_GP1 = 0x08000000 | mode;
	GPU_GP1 = 0x06000000 | left | ((left + 2560) << 12);
	GPU_GP1 = 0x07000000 | top | ((top + height) << 10);
	GPU_GP1 = 0x05000000 | (u32)x | ((u32)y << 10);
}

static void init_video(u32 mode)
{
	GPU_GP1 = 0x00000000;
	set_video_mode(mode, 0, 0);
	GPU_GP1 = 0x03000000;
	GPU_GP1 = 0x04000002; /* DMA: from the CPU to the GPU */
	DMA_DPCR = 0x07654321 | 0x08888888;
	DMA_DICR = 0;
}

static void set_draw_area(int x, int y, int width, int height)
{
	gp0(0xE1000400); /* can draw to the picture that is shown */
	gp0(0xE3000000 | (u32)x | ((u32)y << 10));
	gp0(0xE4000000 | (u32)(x + width - 1) | ((u32)(y + height - 1) << 10));
	gp0(0xE5000000 | (u32)x | ((u32)y << 11));
	gp0(0xE6000000);
}

static void fill_rect(u32 color, int x, int y, int width, int height)
{
	gp0(0x02000000 | color);
	arg(XY(x, y));
	arg(XY(width, height));
}

/* Blocks of 16 words */
static void upload(const void* data, int x, int y, int width, int height, int use_dma)
{
	const u32* words = (const u32*)data;
	u32 count = (u32)(width * height) / 2;
	gp0(0x01000000);
	gp0(0xA0000000);
	arg(XY(x, y));
	arg(XY(width, height));
	if(use_dma) {
		DMA_MADR(2) = (u32)data & 0x1FFFFF;
		DMA_BCR(2) = 16 | ((count / 16) << 16);
		DMA_CHCR(2) = 0x01000201;
		while(DMA_CHCR(2) & 0x01000000) {
		}
	} else {
		while(count--) {
			arg(*words++);
		}
	}
}

static u16 texture16[64 * 64] __attribute__((aligned(4)));
static u16 texture8[32 * 64] __attribute__((aligned(4)));
static u16 texture4[16 * 64] __attribute__((aligned(4)));
static u16 colors[256] __attribute__((aligned(4)));

/* Textures of 64x64 pixels: 4 bits at (640,0), 8 bits at (640,64) and 16 bits at (640,128). Colors at (640,256) and (640,257). */
static void init_textures(void)
{
	int x;
	int y;
	for(y = 0; y < 64; y++) {
		for(x = 0; x < 64; x++) {
			u32 color4 = (u32)((x >> 2) ^ (y >> 2)) & 15;
			u32 color8 = (u32)(x * 4 + y) & 255;
			texture4[y * 16 + (x >> 2)] = (u16)((texture4[y * 16 + (x >> 2)] & ~(15 << ((x & 3) * 4))) | (color4 << ((x & 3) * 4)));
			texture8[y * 32 + (x >> 1)] = (u16)((texture8[y * 32 + (x >> 1)] & ~(255 << ((x & 1) * 8))) | (color8 << ((x & 1) * 8)));
			texture16[y * 64 + x] = (u16)(((x ^ y) & 8 ? 0x8000 : 0) | RGB15(x >> 1, y >> 1, (x + y) >> 2));
		}
	}
	for(x = 0; x < 256; x++) {
		colors[x] = (u16)(RGB15(x & 31, (x >> 3) & 31, 31 - (x >> 3)) | (x & 32 ? 0x8000 : 0));
	}
	upload(texture4, 640, 0, 16, 64, 0);
	upload(texture8, 640, 64, 32, 64, 1);
	upload(texture16, 640, 128, 64, 64, 1);
	colors[0] = 0; /* transparent */
	upload(colors, 640, 256, 256, 1, 1);
	for(x = 0; x < 16; x++) {
		colors[x] = (u16)(x == 0 ? 0 : RGB15(31 - x, x * 2, (x * 5) & 31) | 0x8000);
	}
	upload(colors, 640, 257, 16, 1, 0);
}

#define CLUT(x, y) (((u32)(y) << 6 | (u32)(x) >> 4) << 16)
#define TEXPAGE(mode, blend) ((u32)(10 | ((blend) << 5) | ((mode) << 7)) << 16)

static void textured_quad(u32 command, int x, int y, int size, int mode, int blend, u32 v)
{
	gp0(command);
	arg(XY(x, y));
	arg(CLUT(640, mode == 0 ? 257 : 256) | (v << 8));
	arg(XY(x + size, y));
	arg(TEXPAGE(mode, blend) | (v << 8) | 63);
	arg(XY(x, y + size));
	arg(((v + 63) << 8));
	arg(XY(x + size, y + size));
	arg(((v + 63) << 8) | 63);
}

/* ---- The processor for the 3D calculations (GTE) ---- */

#define GTE_SET_DATA(reg, value) __asm__ volatile("mtc2 %0, $" #reg "\n\tnop\n\tnop" : : "r"(value))
#define GTE_SET_CONTROL(reg, value) __asm__ volatile("ctc2 %0, $" #reg "\n\tnop\n\tnop" : : "r"(value))
#define GTE_GET_DATA(reg, value) __asm__ volatile("nop\n\tmfc2 %0, $" #reg "\n\tnop" : "=r"(value))
#define GTE_COMMAND(command) __asm__ volatile("nop\n\tnop\n\tcop2 " #command "\n\tnop" : : : "memory")

static void gte_init(int center_x, int center_y)
{
	__asm__ volatile("mfc0 $8, $12\n\tnop\n\tlui $9, 0x4000\n\tor $8, $8, $9\n\tmtc0 $8, $12\n\tnop\n\tnop" : : : "$8", "$9");
	GTE_SET_CONTROL(24, center_x << 16);
	GTE_SET_CONTROL(25, center_y << 16);
	GTE_SET_CONTROL(26, 256); /* distance of the picture */
	GTE_SET_CONTROL(27, 0);
	GTE_SET_CONTROL(28, 0);
	GTE_SET_CONTROL(29, 0x155);
	GTE_SET_CONTROL(30, 0x100);
}

static void gte_set_rotation(u32 angle_y, u32 angle_x, int distance)
{
	s32 sy = sine(angle_y);
	s32 cy = sine(angle_y + 64);
	s32 sx = sine(angle_x);
	s32 cx = sine(angle_x + 64);
	s32 m[9];
	m[0] = cy;
	m[1] = 0;
	m[2] = sy;
	m[3] = sx * sy >> 12;
	m[4] = cx;
	m[5] = -(sx * cy >> 12);
	m[6] = -(cx * sy >> 12);
	m[7] = sx;
	m[8] = cx * cy >> 12;
	GTE_SET_CONTROL(0, XY(m[0], m[1]));
	GTE_SET_CONTROL(1, XY(m[2], m[3]));
	GTE_SET_CONTROL(2, XY(m[4], m[5]));
	GTE_SET_CONTROL(3, XY(m[6], m[7]));
	GTE_SET_CONTROL(4, m[8]);
	GTE_SET_CONTROL(5, 0);
	GTE_SET_CONTROL(6, 0);
	GTE_SET_CONTROL(7, distance);
}

/* Draws a cube with textures and lights at the corners */
static void draw_cube(u32 angle)
{
	static const u8 faces[6][4] = { { 0, 1, 2, 3 }, { 5, 4, 7, 6 }, { 4, 0, 6, 2 }, { 1, 5, 3, 7 }, { 4, 5, 0, 1 }, { 2, 3, 6, 7 } };
	u32 screen[8];
	s32 area;
	int i;
	gte_set_rotation(angle, angle / 2 + 20, 400);
	for(i = 0; i < 8; i++) {
		s32 x = i & 1 ? 60 : -60;
		s32 y = i & 2 ? 60 : -60;
		s32 z = i & 4 ? 60 : -60;
		GTE_SET_DATA(0, XY(x, y));
		GTE_SET_DATA(1, z);
		GTE_COMMAND(0x0180001); /* RTPS: rotation, translation, perspective */
		GTE_GET_DATA(14, screen[i]);
	}
	for(i = 0; i < 6; i++) {
		const u8* f = faces[i];
		GTE_SET_DATA(12, screen[f[0]]);
		GTE_SET_DATA(13, screen[f[1]]);
		GTE_SET_DATA(14, screen[f[2]]);
		GTE_COMMAND(0x1400006); /* NCLIP: which side is seen */
		GTE_GET_DATA(24, area);
		if(area > 0) {
			int mode = i % 3;
			u32 v = (u32)mode * 64;
			gp0(0x3C000000 | RGB24(160, 160, 160));
			arg(screen[f[0]]);
			arg(CLUT(640, mode == 0 ? 257 : 256) | (v << 8));
			arg(RGB24(255, 64, 64));
			arg(screen[f[1]]);
			arg(TEXPAGE(mode, 0) | (v << 8) | 63);
			arg(RGB24(64, 255, 64));
			arg(screen[f[2]]);
			arg((v + 63) << 8);
			arg(RGB24(64, 64, 255));
			arg(screen[f[3]]);
			arg(((v + 63) << 8) | 63);
		}
	}
}

static void draw_scene(u32 frame, int x, int y, int width)
{
	int i;
	set_draw_area(x, y, width, 240);
	fill_rect(RGB24(24, 16, 40), x, y, (width + 15) & ~15, 240);

	/* Background: 4 colors, with dithering */
	gp0(0xE1000600);
	gp0(0x38000000 | RGB24(10, 40, 90));
	arg(XY(8, 8));
	arg(RGB24(90, 20, 10));
	arg(XY(width - 8, 8));
	arg(RGB24(20, 90, 30));
	arg(XY(8, 232));
	arg(RGB24(120, 110, 20));
	arg(XY(width - 8, 232));

	draw_cube(frame);

	/* The 4 types of transparency, for a color and for a texture */
	for(i = 0; i < 4; i++) {
		int left = 16 + i * 44;
		textured_quad(0x2F000000, left, 176, 40, 2, i, 128);
		gp0(0xE1000400 | (u32)(i << 5));
		gp0(0x2A000000 | RGB24(120, 60, 200));
		arg(XY(left, 12));
		arg(XY(left + 36, 16));
		arg(XY(left + 4, 44));
		arg(XY(left + 40, 48));
	}

	/* Lines */
	gp0(0x58FFFFFF);
	for(i = 0; i < 8; i++) {
		if(i) {
			arg((u32)(0x202020 * i));
		}
		arg(XY(200 + (sine((u32)(i * 36) + frame) * 30 >> 12), 206 + (sine((u32)(i * 36) + frame + 64) * 24 >> 12)));
	}
	arg(0x55555555);

	/* Rectangles: 16x16 and 8x8 with a texture (4 bits), other sizes, one pixel */
	gp0(0xE100040A);
	for(i = 0; i < 6; i++) {
		gp0(i & 1 ? 0x7D000000 : 0x75000000);
		arg(XY(240 + (int)((frame + (u32)i * 17) & 31), 60 + i * 18));
		arg(CLUT(640, 257) | (u32)(i * 8) | ((u32)(i * 4) << 8));
	}
	gp0(0x60FF8000);
	arg(XY(280, 40));
	arg(XY(13, 5));
	gp0(0x6800FFFF);
	arg(XY(290, 50));
}

static void test_polygons(void)
{
	u32 frame = 0;
	init_video(1);
	init_textures();
	gte_init(160, 110);
	for(;;) {
		int buffer = (int)(frame & 1) * 240;
		draw_scene(frame, 0, buffer, 320);
		while(!(GPU_STAT & (1 << 26)) || !(GPU_STAT & (1 << 28))) {
		}
		wait_vblank();
		GPU_GP1 = 0x05000000 | ((u32)buffer << 10);
		frame++;
		RESULT(0) = frame;
	}
}

/* All the sizes of pictures: 6 frames each. RESULT(1): the mode. */
static void test_modes(void)
{
	static const u16 modes[][2] = { { 0x00, 256 }, { 0x01, 320 }, { 0x40, 368 }, { 0x02, 512 }, { 0x03, 640 }, { 0x24, 256 }, { 0x25, 320 }, { 0x26, 512 }, { 0x27, 640 }, { 0x11, 320 }, { 0x08, 256 }, { 0x09, 320 }, { 0x2F, 640 } };
	u32 frame = 0;
	u32 i;
	init_video(1);
	init_textures();
	gte_init(160, 110);
	for(;;) {
		for(i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
			int width = modes[i][1];
			int j;
			draw_scene(frame, 0, 0, width);
			draw_scene(frame, 0, 240, width);
			wait_vblank();
			set_video_mode(modes[i][0], 0, 0);
			GPU_GP1 = 0x03000000;
			RESULT(1) = modes[i][0];
			for(j = 0; j < 6; j++) {
				wait_vblank();
				frame++;
				RESULT(0) = frame;
			}
		}
	}
}

/* ---- Controllers and memory cards ---- */

static u8 pad_data[2][32];

static void pad_init(void)
{
	JOY_CTRL = 0x0040;
	JOY_BAUD = 0x0088;
	JOY_MODE = 0x000D;
	JOY_CTRL = 0;
}

/* Sends a byte and returns the answer. ack: set when the device waits for another byte. */
static u8 pad_exchange(u8 value, int port, int* ack)
{
	u32 timeout = 0;
	u8 answer;
	JOY_DATA = value;
	while(!(JOY_STAT & 2)) {
	}
	answer = JOY_DATA;
	*ack = 0;
	while(timeout++ < 200) {
		if(JOY_STAT & 0x200) {
			*ack = 1;
			break;
		}
	}
	while(JOY_STAT & 0x80) {
	}
	JOY_CTRL = (u16)(0x1013 | (port << 13));
	return answer;
}

static void pad_select(int port)
{
	JOY_CTRL = (u16)(0x1003 | (port << 13));
	(void)JOY_DATA; /* old data */
	delay(40);
}

static void pad_release(void)
{
	JOY_CTRL = 0;
	delay(40);
}

/* Sends a command to a controller. Returns the number of bytes of the answer. */
static int pad_command(int port, const u8* command, int length, u8* answer)
{
	int ack = 0;
	int count = 0;
	pad_select(port);
	pad_exchange(0x01, port, &ack);
	while(ack && count < length) {
		answer[count] = pad_exchange(command[count], port, &ack);
		count++;
	}
	pad_release();
	return count;
}

/* The Justifier (light gun) sends a signal when the beam of the TV is where it points: RESULT(24): 1 when there was one, 25 and 26: line and
   pixel, from the timers */
static void wait_vblank_and_light(void)
{
	u32 found = 0;
	while(!(I_STAT & 1)) {
		if(!found && (I_STAT & (1 << 10))) {
			RESULT(26) = TIMER_VALUE(0) & 0xFFFF;
			RESULT(25) = TIMER_VALUE(1) & 0xFFFF;
			found = 1;
		}
	}
	RESULT(24) = found;
	I_STAT = ~((1u << 10) | 1);
	TIMER_MODE(0) = 0x0103; /* pixels, starts again at each line */
	TIMER_MODE(1) = 0x0100; /* lines */
}

/* RESULT 1 to 8: port 1 (number of bytes, type, then the bytes), 9 to 16: port 2. RESULT(17), written by psx-check: 2 bytes for the
   controllers. DualShock: vibration (small motor, big motor). Justifier: $10 to use the light. */
static void test_input(void)
{
	u32 frame = 0;
	int port;
	int i;
	init_video(1);
	set_draw_area(0, 0, 320, 240);
	pad_init();
	for(port = 0; port < 2; port++) {
		/* Vibration: only used by the DualShock */
		static const u8 enter[9] = { 0x43, 0, 1, 0, 0, 0, 0, 0, 0 };
		static const u8 vibration[9] = { 0x4D, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0 };
		static const u8 leave[9] = { 0x43, 0, 0, 0, 0, 0, 0, 0, 0 };
		pad_command(port, enter, 9, pad_data[port]);
		pad_command(port, vibration, 9, pad_data[port]);
		pad_command(port, leave, 9, pad_data[port]);
	}
	for(;;) {
		wait_vblank_and_light();
		for(port = 0; port < 2; port++) {
			u8 command[17] = { 0x42 };
			u8* data = pad_data[port];
			int count;
			command[2] = (u8)RESULT(17);
			command[3] = (u8)(RESULT(17) >> 8);
			for(i = 0; i < 17; i++) {
				data[i] = 0;
			}
			count = pad_command(port, command, 17, data);
			RESULT(1 + port * 8) = (u32)count;
			RESULT(2 + port * 8) = data[0];
			for(i = 0; i < 6; i++) {
				RESULT(3 + port * 8 + i) = data[2 + i];
			}
		}
		fill_rect(RGB24(pad_data[0][2] | 0x40, pad_data[0][3] | 0x40, frame | 0x40), 0, 0, 320, 240);
		frame++;
		RESULT(0) = frame;
	}
}

static int card_read(int slot, u32 sector, u8* data)
{
	int ack;
	int i;
	u8 checksum = (u8)((sector >> 8) ^ sector);
	u8 value;
	pad_select(slot);
	pad_exchange(0x81, slot, &ack);
	if(!ack) {
		pad_release();
		return -1;
	}
	pad_exchange(0x52, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange((u8)(sector >> 8), slot, &ack);
	pad_exchange((u8)sector, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange(0, slot, &ack);
	for(i = 0; i < 128; i++) {
		data[i] = pad_exchange(0, slot, &ack);
		checksum ^= data[i];
	}
	value = pad_exchange(0, slot, &ack);
	i = pad_exchange(0, slot, &ack);
	pad_release();
	return value == checksum && i == 0x47 ? 0 : -2;
}

static int card_write(int slot, u32 sector, const u8* data)
{
	int ack;
	int i;
	u8 checksum = (u8)((sector >> 8) ^ sector);
	pad_select(slot);
	pad_exchange(0x81, slot, &ack);
	if(!ack) {
		pad_release();
		return -1;
	}
	pad_exchange(0x57, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange((u8)(sector >> 8), slot, &ack);
	pad_exchange((u8)sector, slot, &ack);
	for(i = 0; i < 128; i++) {
		pad_exchange(data[i], slot, &ack);
		checksum ^= data[i];
	}
	pad_exchange(checksum, slot, &ack);
	pad_exchange(0, slot, &ack);
	pad_exchange(0, slot, &ack);
	i = pad_exchange(0, slot, &ack);
	pad_release();
	return i == 0x47 ? 0 : -2;
}

/* Counts how many times the program was started, in the sector 64 of both cards. RESULT 1 and 2: the numbers before, or $FFFFFFFF
   without a card. RESULT 3 and 4: the first 2 bytes of the cards ("MC"). */
static void test_cards(void)
{
	static u8 data[128];
	int slot;
	int i;
	init_video(1);
	pad_init();
	wait_vblank();
	for(slot = 0; slot < 2; slot++) {
		RESULT(1 + slot) = 0xFFFFFFFF;
		if(card_read(slot, 0, data) == 0) {
			RESULT(3 + slot) = (u32)data[0] | ((u32)data[1] << 8);
			if(card_read(slot, 64, data) == 0) {
				u32 count = data[0] == 'T' ? data[1] : 0;
				RESULT(1 + slot) = count;
				data[0] = 'T';
				data[1] = (u8)(count + 1);
				for(i = 2; i < 128; i++) {
					data[i] = (u8)(i * 3 + slot);
				}
				if(card_write(slot, 64, data) != 0) {
					RESULT(1 + slot) = 0xFFFFFFFE;
				}
			}
		}
	}
	RESULT(0) = 1;
	for(;;) {
		wait_vblank();
	}
}

/* ---- Sound ---- */

/* 16 periods of a sine wave in ADPCM blocks (28 samples in 16 bytes), without the filters: 4 bits for each sample */
static u8 sound_data[64 * 16] __attribute__((aligned(4)));

static void spu_wait(u32 mask, u32 value)
{
	while((SPU(0x1AE) & mask) != value) {
	}
}

static void spu_upload(const void* data, u32 address, u32 size, int use_dma)
{
	const u16* words = (const u16*)data;
	u32 i;
	SPU(0x1AC) = 0x0004;
	SPU(0x1AA) = 0xC000;
	spu_wait(0x30, 0x00);
	SPU(0x1A6) = (u16)(address >> 3);
	if(use_dma) {
		SPU(0x1AA) = 0xC020;
		spu_wait(0x30, 0x20);
		DMA_DPCR = 0x07654321 | 0x08888888;
		DMA_MADR(4) = (u32)data & 0x1FFFFF;
		DMA_BCR(4) = 16 | ((size / 64) << 16);
		DMA_CHCR(4) = 0x01000201;
		while(DMA_CHCR(4) & 0x01000000) {
		}
	} else {
		while(size) {
			for(i = 0; i < 32 && size; i++, size -= 2) {
				SPU(0x1A8) = *words++;
			}
			SPU(0x1AA) = 0xC010;
			spu_wait(0x30, 0x10);
			spu_wait(0x400, 0);
			SPU(0x1AA) = 0xC000;
			spu_wait(0x30, 0x00);
		}
	}
	spu_wait(0x400, 0);
	SPU(0x1AA) = 0xC000;
}

static void spu_init(void)
{
	int i;
	SPU(0x1AA) = 0;
	SPU(0x180) = 0;
	SPU(0x182) = 0;
	for(i = 0; i < 24; i++) {
		SPU_VOICE(i, 0) = 0;
		SPU_VOICE(i, 2) = 0;
		SPU_VOICE(i, 4) = 0;
	}
	SPU(0x18C) = 0xFFFF; /* all the voices off */
	SPU(0x18E) = 0x00FF;
	SPU(0x190) = 0;
	SPU(0x192) = 0;
	SPU(0x194) = 0;
	SPU(0x196) = 0;
	SPU(0x198) = 0;
	SPU(0x19A) = 0;
	SPU(0x1AA) = 0xC000;
}

/* A loop of 28 samples: 44100 / 28 = 1575 Hz at the normal speed */
static void make_wave(void)
{
	int i;
	int block;
	for(block = 0; block < 64; block++) {
		u8* out = &sound_data[block * 16];
		out[0] = 0x02; /* 4 bits << 10 */
		out[1] = (u8)(block == 0 ? 0x04 : (block == 63 ? 0x03 : 0x00));
		for(i = 0; i < 14; i++) {
			s32 a = sine((u32)(i * 2) * 256 / 28) * 7 / 4096;
			s32 b = sine((u32)(i * 2 + 1) * 256 / 28) * 7 / 4096;
			out[2 + i] = (u8)((a & 15) | ((b & 15) << 4));
		}
	}
}

static void play_voice(int voice, u32 address, u32 pitch, u32 left, u32 right)
{
	SPU_VOICE(voice, 0) = (u16)left;
	SPU_VOICE(voice, 2) = (u16)right;
	SPU_VOICE(voice, 4) = (u16)pitch;
	SPU_VOICE(voice, 6) = (u16)(address >> 3);
	SPU_VOICE(voice, 8) = 0x00FF;
	SPU_VOICE(voice, 10) = 0x0000;
	if(voice < 16) {
		SPU(0x188) = (u16)(1 << voice);
		SPU(0x18A) = 0;
	} else {
		SPU(0x188) = 0;
		SPU(0x18A) = (u16)(1 << (voice - 16));
	}
}

/* 441 Hz on the left, 882 Hz on the right, then more voices: noise, envelope, changes of the speed */
static void test_sound(void)
{
	u32 frame = 0;
	init_video(1);
	set_draw_area(0, 0, 320, 240);
	make_wave();
	spu_init();
	spu_upload(sound_data, 0x1000, sizeof(sound_data), 0);
	spu_upload(sound_data, 0x2000, sizeof(sound_data), 1);
	play_voice(0, 0x1000, 0x1000 * 441 / 1575, 0x3000, 0);
	delay(200);
	play_voice(1, 0x2000, 0x1000 * 882 / 1575, 0, 0x3000);
	SPU(0x180) = 0x3FFF;
	SPU(0x182) = 0x3FFF;
	for(;;) {
		wait_vblank();
		frame++;
		RESULT(0) = frame;
		RESULT(1) = SPU_VOICE(0, 12);
		if(RESULT(2)) {
			/* psx-check has heard the two notes */
			u32 step = frame & 63;
			if(step == 0) {
				play_voice(2, 0x1000, 0x0800 + (frame << 3 & 0x7FF), 0x2000, 0x2000);
				SPU_VOICE(2, 8) = 0x8FA5;
				SPU_VOICE(2, 10) = 0x5FC5;
			} else if(step == 16) {
				SPU(0x194) = 1 << 3;
				play_voice(3, 0x1000, 0x1000, 0x1000, 0x2800);
			} else if(step == 40) {
				SPU(0x18C) = (1 << 2) | (1 << 3);
			}
			SPU_VOICE(0, 4) = (u16)(0x400 + (sine(frame * 3) >> 3));
		}
		fill_rect(RGB24(frame * 2, 32, 64), 0, 0, 320, 240);
	}
}

/* ---- Processor ---- */

static u32 hash_value(u32 hash, u32 value)
{
	hash ^= value;
	hash *= 0x01000193;
	return hash ^ (hash >> 15);
}

/* Calculations of the processor and of the GTE, unaligned accesses, timers. RESULT 1 to 8. */
static void test_processor(void)
{
	static u32 buffer[64];
	u32 frame = 0;
	init_video(1);
	set_draw_area(0, 0, 320, 240);
	gte_init(160, 120);
	RESULT(1) = RESULT(2) = RESULT(3) = RESULT(4) = 0x811C9DC5;
	for(;;) {
		int i;
		u32 hash = RESULT(1);
		for(i = 0; i < 40; i++) {
			u32 a = next_random();
			u32 b = next_random() >> (a & 31);
			hash = hash_value(hash, a + b);
			hash = hash_value(hash, (a << (b & 31)) ^ (a >> (b & 15)) ^ (u32)((s32)a >> (b & 31)));
			hash = hash_value(hash, a * b);
			hash = hash_value(hash, (u32)(((unsigned long long)a * b) >> 32));
			hash = hash_value(hash, (u32)(((long long)(s32)a * (s32)b) >> 32));
			hash = hash_value(hash, b ? a / b : 0);
			hash = hash_value(hash, b ? a % b : 0);
			hash = hash_value(hash, b ? (u32)((s32)a / (s32)(b | 2)) : 0);
			hash = hash_value(hash, ((s32)a < (s32)b) | ((a < b) << 1));
		}
		RESULT(1) = hash;

		/* Memory: all the sizes, also at odd addresses */
		hash = RESULT(2);
		for(i = 0; i < 64; i++) {
			u32 value = next_random();
			u8* bytes = (u8*)buffer + (value & 0x7F);
			struct __attribute__((packed)) unaligned { u32 value; }* word = (struct unaligned*)(bytes + 3);
			*bytes = (u8)(value >> 8);
			word->value = value;
			((u16*)buffer)[(value >> 7) & 63] ^= (u16)value;
			hash = hash_value(hash, word->value + (u32)(s32)(s8)bytes[1] + (u32)(s32)((s16*)buffer)[(value >> 13) & 63]);
			REG32(SCRATCHPAD + (value & 0x3FC)) = hash;
			hash = hash_value(hash, REG16(SCRATCHPAD + ((value >> 10) & 0x3FE)));
		}
		RESULT(2) = hash;

		/* GTE */
		hash = RESULT(3);
		for(i = 0; i < 24; i++) {
			u32 value;
			gte_set_rotation(next_random(), next_random(), (int)(next_random() & 0x3FFF) + 100);
			GTE_SET_DATA(0, next_random());
			GTE_SET_DATA(1, (s32)(s16)next_random());
			GTE_SET_DATA(2, next_random());
			GTE_SET_DATA(3, (s32)(s16)next_random());
			GTE_SET_DATA(4, next_random());
			GTE_SET_DATA(5, (s32)(s16)next_random());
			GTE_SET_DATA(6, next_random());
			GTE_COMMAND(0x0280030); /* RTPT */
			GTE_GET_DATA(12, value);
			hash = hash_value(hash, value);
			GTE_GET_DATA(13, value);
			hash = hash_value(hash, value);
			GTE_GET_DATA(14, value);
			hash = hash_value(hash, value);
			GTE_COMMAND(0x1400006); /* NCLIP */
			GTE_GET_DATA(24, value);
			hash = hash_value(hash, value);
			GTE_COMMAND(0x158002D); /* AVSZ3 */
			GTE_GET_DATA(7, value);
			hash = hash_value(hash, value);
			GTE_COMMAND(0x0E80413); /* NCDS */
			GTE_GET_DATA(22, value);
			hash = hash_value(hash, value);
			GTE_SET_DATA(30, value);
			GTE_GET_DATA(31, value);
			hash = hash_value(hash, value);
		}
		RESULT(3) = hash;

		/* Timers: the lines of the picture, and the clock divided by 8 */
		TIMER_MODE(1) = 0x0100;
		TIMER_MODE(2) = 0x0200;
		delay(300);
		RESULT(5) = TIMER_VALUE(2);
		RESULT(6) = TIMER_VALUE(1);

		fill_rect(hash & 0xFFFFFF, 0, 0, 320, 240);
		wait_vblank();
		frame++;
		RESULT(0) = frame;
	}
}

/* ---- Disc ---- */

static u8 cd_response[16];
static u32 sector_buffer[2352 / 4];

static void cd_ack(void)
{
	CD_INDEX = 1;
	CD_REG(3) = 0x5F;
	delay(10);
	CD_INDEX = 0;
}

/* Waits for the drive's next answer. Returns its type (1: data, 2: complete, 3: accepted, 4: end, 5: error). */
static int cd_wait(void)
{
	int type;
	int i;
	CD_INDEX = 1;
	while(!((type = CD_REG(3) & 7))) {
	}
	for(i = 0; i < 16; i++) {
		cd_response[i] = CD_INDEX & 0x20 ? CD_REG(1) : 0;
	}
	cd_ack();
	return type;
}

static void cd_send(u8 command, int count, u8 a, u8 b, u8 c)
{
	while(CD_INDEX & 0x80) {
	}
	CD_INDEX = 0;
	if(count > 0) {
		CD_REG(2) = a;
	}
	if(count > 1) {
		CD_REG(2) = b;
	}
	if(count > 2) {
		CD_REG(2) = c;
	}
	CD_REG(1) = command;
}

/* Other answers can come first: the end of a track, the next sector */
static int cd_wait_for(int expected)
{
	int type;
	do {
		type = cd_wait();
	} while(type != expected && type != 5);
	return type;
}

static int cd_command(u8 command, int count, u8 a, u8 b, u8 c)
{
	cd_send(command, count, a, b, c);
	return cd_wait_for(3);
}

static u8 to_bcd(u32 value) { return (u8)(value / 10 * 16 + value % 10); }

static void cd_set_position(u32 sector)
{
	sector += 150;
	cd_command(0x02, 3, to_bcd(sector / 75 / 60), to_bcd(sector / 75 % 60), to_bcd(sector % 75));
}

static void cd_read_data(void)
{
	CD_INDEX = 0;
	CD_REG(3) = 0;
	CD_REG(3) = 0x80;
	while(!(CD_INDEX & 0x40)) {
	}
	DMA_MADR(3) = (u32)sector_buffer & 0x1FFFFF;
	DMA_BCR(3) = 512 | (1 << 16);
	DMA_CHCR(3) = 0x11000000;
	while(DMA_CHCR(3) & 0x01000000) {
	}
	CD_REG(3) = 0;
}

static u8 cd_status(void)
{
	cd_command(0x01, 0, 0, 0, 0);
	return cd_response[0];
}

/* Reads sectors of the first track, then plays the second one. When the disc is changed: again.
   RESULT(1): number of discs, 2: number of tracks, 3: start of the track 2 (minutes, seconds), 4: sectors read, 5: sum of their data,
   6: time for a sector (lines of the picture), 20: 1 when the music plays. */
static void test_disc(void)
{
	u32 frame = 0;
	u32 discs = 0;
	init_video(1);
	set_draw_area(0, 0, 320, 240);
	DMA_DPCR = 0x07654321 | 0x08888888;
	DMA_DICR = 0;
	I_MASK = 0;
	spu_init();
	SPU(0x180) = 0x3FFF;
	SPU(0x182) = 0x3FFF;
	SPU(0x1B0) = 0x7FFF;
	SPU(0x1B2) = 0x7FFF;
	SPU(0x1AA) = 0xC001;

	for(;;) {
		u32 sum = 0;
		u32 i;
		u32 j;
		int type;
		CD_INDEX = 1;
		CD_REG(2) = 0x1F;
		cd_ack();
		cd_command(0x0A, 0, 0, 0, 0); /* start of the drive */
		cd_wait_for(2);
		CD_INDEX = 2;
		CD_REG(2) = 0x80; /* volume of the music */
		CD_REG(3) = 0;
		CD_INDEX = 3;
		CD_REG(1) = 0x80;
		CD_REG(2) = 0;
		CD_REG(3) = 0x20;
		CD_INDEX = 0;

		/* Type of the disc: the drive needs some time after it was closed */
		do {
			for(i = 0; i < 10; i++) {
				wait_vblank();
			}
			type = cd_command(0x1A, 0, 0, 0, 0);
			if(type == 3) {
				type = cd_wait_for(2);
			}
		} while(type != 2);
		RESULT(7) = (u32)cd_response[4] | ((u32)cd_response[5] << 8) | ((u32)cd_response[6] << 16) | ((u32)cd_response[7] << 24);

		cd_command(0x13, 0, 0, 0, 0);
		RESULT(2) = cd_response[2];
		cd_command(0x14, 1, 0x02, 0, 0);
		RESULT(3) = ((u32)cd_response[1] << 8) | cd_response[2];

		/* 8 sectors, at the double speed */
		cd_command(0x0E, 1, 0x80, 0, 0);
		cd_set_position(200);
		TIMER_MODE(1) = 0x0100;
		cd_command(0x06, 0, 0, 0, 0);
		for(i = 0; i < 8; i++) {
			cd_wait_for(1);
			if(i == 1) {
				TIMER_MODE(1) = 0x0100;
			}
			cd_read_data();
			for(j = 0; j < 512; j++) {
				sum += sector_buffer[j] * (j + 1);
			}
		}
		RESULT(6) = TIMER_VALUE(1) / 6;
		cd_command(0x09, 0, 0, 0, 0);
		cd_wait_for(2);
		RESULT(4) = 8;
		RESULT(5) = sum;
		discs++;
		RESULT(1) = discs;

		/* Music: again and again */
		cd_command(0x0E, 1, 0x01, 0, 0);
		cd_command(0x03, 1, 0x02, 0, 0);
		RESULT(20) = 1;
		for(;;) {
			wait_vblank();
			frame++;
			RESULT(0) = frame;
			fill_rect(RGB24(frame * 3, sum, sum >> 8), 0, 0, 320, 240);
			if((frame & 15) == 0) {
				u8 status = cd_status();
				if(status & 0x10) {
					break; /* open */
				} else if(!(status & 0x80)) {
					cd_command(0x03, 1, 0x02, 0, 0);
				}
			}
		}
		RESULT(20) = 0;
		/* Wait until the drive is closed again */
		while(cd_status() & 0x10) {
			wait_vblank();
			frame++;
			RESULT(0) = frame;
		}
	}
}

/* ---- Memory ---- */

/* psx-check freezes bytes here, and looks at what the program still changes. All the types of writes, again and again. */
static void test_writes(void)
{
	static u32 source[32];
	u32 frame = 0;
	int i;
	init_video(1);
	init_textures();
	spu_init();
	DMA_DPCR = 0x07654321 | 0x08888888;
	for(;;) {
		u32 block;
		for(block = 0; block < 2; block++) {
			/* Work RAM and scratchpad. 32, 16 and 8 bits, and the 2 instructions for words at odd addresses */
			u32 base = block == 0 ? 0x80140000 : SCRATCHPAD + 0x100;
			for(i = 0; i < 8; i++) {
				REG32(base + (u32)i * 4) = next_random();
			}
			for(i = 0; i < 16; i++) {
				REG16(base + 0x20 + (u32)i * 2) = (u16)next_random();
			}
			for(i = 0; i < 32; i++) {
				REG8(base + 0x40 + (u32)i) = (u8)next_random();
			}
			for(i = 0; i < 8; i++) {
				REG32(base + 0x60 + (u32)i * 4) = next_random();
			}
			for(i = 0; i < 7; i++) {
				u32 value = next_random();
				u32 address = base + 0x60 + (u32)i * 4 + (u32)(i & 3);
				__asm__ volatile("swl %0, 3(%1)\n\tswr %0, 0(%1)" : : "r"(value), "r"(address) : "memory");
			}
		}

		/* The same memory at the other addresses of the processor */
		for(i = 0; i < 8; i++) {
			REG32(0xA0140080 + (u32)i * 4) = next_random();
			REG32(0x00140000 + 0xA0 + (u32)i * 4) = next_random();
			REG32(0x80340000 + 0xC0 + (u32)i * 4) = next_random();
		}

		/* DMA to the work RAM, from the video RAM */
		for(i = 0; i < 32; i++) {
			source[i] = next_random();
		}
		upload(source, 512, 400, 16, 4, 1);
		gp0(0xC0000000);
		arg(XY(512, 400));
		arg(XY(16, 4));
		GPU_GP1 = 0x04000003;
		while(!(GPU_STAT & (1 << 27))) {
		}
		DMA_MADR(2) = 0x00140100;
		DMA_BCR(2) = 16 | (2 << 16);
		DMA_CHCR(2) = 0x01000200;
		while(DMA_CHCR(2) & 0x01000000) {
		}
		GPU_GP1 = 0x04000002;

		/* Video RAM: data of the processor, fill, copy, drawing */
		for(i = 0; i < 32; i++) {
			source[i] = next_random();
		}
		set_draw_area(512, 256, 256, 256);
		upload(source, 512, 256, 16, 1, 0);
		fill_rect(next_random() & 0xFFFFFF, 512, 257, 16, 1);
		upload(source, 512, 300, 16, 4, 0);
		gp0(0x80000000);
		arg(XY(512, 300));
		arg(XY(512, 258));
		arg(XY(16, 1));
		gp0(0x60000000 | (next_random() & 0xFFFFFF));
		arg(XY(0, 3));
		arg(XY(16, 1));

		/* Sound RAM */
		spu_upload(source, 0x4000, 64, 0);
		for(i = 0; i < 32; i++) {
			source[i] = next_random();
		}
		spu_upload(source, 0x4040, 64, 1);

		/* What the processor reads */
		for(i = 0; i < 12; i++) {
			RESULT(16 + i) = REG32(0x80140000 + (u32)i * 0x20);
		}
		for(i = 0; i < 4; i++) {
			RESULT(32 + i) = REG32(SCRATCHPAD + 0x100 + (u32)i * 0x20);
		}
		frame++;
		RESULT(0) = frame;
		if((frame & 7) == 0) {
			wait_vblank();
		}
	}
}

/* Memory viewer and cheats. RESULT 1 and 2: the words at $80140000 and $80140004, 3 and 4: the ones at the start of the scratchpad. */
static void test_memory(void)
{
	u32 frame = 0;
	int i;
	init_video(1);
	init_textures();
	spu_init();
	make_wave();
	spu_upload(sound_data, 0x1000, sizeof(sound_data), 1);
	REG32(0x80140000) = 0x11223344;
	REG32(0x80140004) = 0x55667788;
	for(i = 0; i < 256; i++) {
		REG8(0x80140100 + (u32)i) = (u8)i;
		REG8(SCRATCHPAD + 0x100 + (u32)i) = (u8)(255 - i);
	}
	REG32(SCRATCHPAD) = 0xAABBCCDD;
	REG32(SCRATCHPAD + 4) = 0x01020304;
	set_draw_area(0, 0, 320, 240);
	fill_rect(RGB24(16, 16, 64), 0, 0, 320, 240);
	pad_init();
	for(;;) {
		int ack;
		wait_vblank();
		for(i = 0; i < 3; i++) {
			textured_quad(0x2D808080, 16 + i * 80, 32, 64, i, 0, (u32)i * 64);
		}
		RESULT(1) = REG32(0x80140000);
		RESULT(2) = REG32(0x80140004);
		RESULT(3) = REG32(SCRATCHPAD);
		RESULT(4) = REG32(SCRATCHPAD + 4);
		/* The controller is read, for the cheats that need a button */
		pad_select(0);
		pad_exchange(0x01, 0, &ack);
		if(ack) {
			pad_exchange(0x42, 0, &ack);
			pad_exchange(0, 0, &ack);
			RESULT(5) = pad_exchange(0, 0, &ack);
			RESULT(5) |= (u32)pad_exchange(0, 0, &ack) << 8;
		}
		pad_release();
		frame++;
		RESULT(0) = frame;
	}
}

/* ---- Movies (MDEC) ---- */

static void test_movie(void)
{
	static const s16 idct[64] = {
		23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 32138, 27245, 18204, 6392, -6393, -18205, -27246, -32139,
		30273, 12539, -12540, -30274, -30274, -12540, 12539, 30273, 27245, -6393, -32139, -18205, 18204, 32138, 6392, -27246,
		23170, -23171, -23171, 23170, 23170, -23171, -23171, 23170, 18204, -32139, 6392, 27245, -27246, -6393, 32138, -18205,
		12539, -30274, 30273, -12540, -12540, 30273, -30274, 12539, 6392, -18205, 27245, -32139, 32138, -27246, 18204, -6393
	};
	static u16 input[64 * 16] __attribute__((aligned(4)));
	static u16 output[16 * 16 * 4] __attribute__((aligned(4)));
	u32 frame = 0;
	u32 i;
	init_video(1);
	set_draw_area(0, 0, 320, 240);
	MDEC_CTRL = 0x80000000;
	MDEC_CTRL = 0x60000000;
	MDEC_DATA = 0x40000001; /* quality tables */
	for(i = 0; i < 32; i++) {
		MDEC_DATA = 0x10101010;
	}
	MDEC_DATA = 0x60000000;
	for(i = 0; i < 32; i++) {
		MDEC_DATA = (u16)idct[i * 2] | ((u32)(u16)idct[i * 2 + 1] << 16);
	}

	for(;;) {
		/* One column of 4 blocks (16x16 pixels) in each frame: 6 parts (colors, brightness) with a few waves for each block */
		u32 column = frame % 20;
		u32 count = 0;
		u32 block;
		for(block = 0; block < 4; block++) {
			u32 part;
			for(part = 0; part < 6; part++) {
				input[count++] = (u16)((8 << 10) | ((next_random() >> 23) - 256 + 128 * 0) % 1024);
				for(i = 0; i < 3; i++) {
					input[count++] = (u16)(((next_random() & 7) << 10) | ((next_random() >> 26) - 32) % 1024);
				}
				input[count++] = 0xFE00;
			}
		}
		while(count % 64) {
			input[count++] = 0xFE00;
		}
		while(MDEC_CTRL & (1 << 29)) {
		}
		MDEC_DATA = 0x38000000 | (count / 2);
		DMA_MADR(0) = (u32)input & 0x1FFFFF;
		DMA_BCR(0) = 32 | ((count / 64) << 16);
		DMA_CHCR(0) = 0x01000201;
		DMA_MADR(1) = (u32)output & 0x1FFFFF;
		DMA_BCR(1) = 32 | ((sizeof(output) / 128) << 16);
		DMA_CHCR(1) = 0x01000200;
		while(DMA_CHCR(1) & 0x01000000) {
		}
		upload(output, (int)column * 16, 32 + (int)(frame / 20 % 2) * 80, 16, 64, 1);
		wait_vblank();
		frame++;
		RESULT(0) = frame;
		RESULT(1) = hash_value(RESULT(1), output[5] | ((u32)output[700] << 16));
	}
}

int main(void)
{
	int i;
	for(i = 0; i < 64; i++) {
		RESULT(i) = 0;
	}
	I_MASK = 0;
	I_STAT = 0;
#if TEST == 0
	test_polygons();
#elif TEST == 1
	test_modes();
#elif TEST == 2
	test_input();
#elif TEST == 3
	test_cards();
#elif TEST == 4
	test_disc();
#elif TEST == 5
	test_sound();
#elif TEST == 6
	test_processor();
#elif TEST == 7
	test_writes();
#elif TEST == 8
	test_memory();
#elif TEST == 9
	test_movie();
#endif
	return 0;
}

/* The compiler uses these for the variables */
void* memset(void* target, int value, u32 count);
void* memset(void* target, int value, u32 count)
{
	u8* out = (u8*)target;
	while(count--) {
		*out++ = (u8)value;
		BARRIER();
	}
	return target;
}

void* memcpy(void* target, const void* source, u32 count);
void* memcpy(void* target, const void* source, u32 count)
{
	u8* out = (u8*)target;
	const u8* in = (const u8*)source;
	while(count--) {
		*out++ = *in++;
		BARRIER();
	}
	return target;
}
