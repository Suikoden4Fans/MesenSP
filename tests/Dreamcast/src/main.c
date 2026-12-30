//Test programs for the Dreamcast core. TEST: number of the program (see build.py)
#include "dreamcast.h"

//Results, read by the checker in the console's memory: always at this address
#define RESULTS ((volatile u32*)0xAC200000)

#define TEST_POLYGONS 0
#define TEST_PICTURE 1
#define TEST_INPUT 2
#define TEST_SOUND 3
#define TEST_DISC 4
#define TEST_MEMORY 5
#define TEST_DEBUG 6
#define TEST_MMU 7
#define TEST_SPEED 8
#define TEST_TLB 9
#define TEST_CODE 10

#if TEST == TEST_POLYGONS

static u16 get_twiddled_position(u32 x, u32 y)
{
	u32 result = 0, bit;
	for(bit = 0; bit < 8; bit++) {
		result |= ((y >> bit) & 1) << (bit * 2) | ((x >> bit) & 1) << (bit * 2 + 1);
	}
	return result;
}

#define TEXTURE_RGB565 TEXTURES
#define TEXTURE_ARGB1555 (TEXTURES + 0x10000)
#define TEXTURE_PALETTE (TEXTURES + 0x20000)
#define TEXTURE_ARGB4444 (TEXTURES + 0x30000)

static void write_textures(void)
{
	u32 x, y;
	for(y = 0; y < 64; y++) {
		for(x = 0; x < 64; x++) {
			//Squares, with one colored corner to see the direction
			u32 light = ((x >> 3) ^ (y >> 3)) & 1;
			u16 color = light ? 0xFFFF : 0x001F;
			if(x < 16 && y < 16) {
				color = 0xF800;
			}
			REG16(VRAM64 + TEXTURE_RGB565 + (y * 64 + x) * 2) = color;
			//A ring with nothing around it
			s32 dx = (s32)x - 32, dy = (s32)y - 32, distance = dx * dx + dy * dy;
			REG16(VRAM64 + TEXTURE_ARGB1555 + get_twiddled_position(x, y) * 2) = distance < 900 && distance > 200 ? 0x8000 | x >> 1 << 10 | y >> 1 << 5 : 0;
			REG16(VRAM64 + TEXTURE_ARGB4444 + get_twiddled_position(x, y) * 2) = (x >> 2) << 12 | 0x0F0 | (y >> 2);
		}
	}
	//8 bits per pixel: 2 pixels are written at the same time
	for(y = 0; y < 64; y++) {
		for(x = 0; x < 64; x += 1) {
			u32 position = get_twiddled_position(x, y);
			volatile u16* data = (volatile u16*)(VRAM64 + TEXTURE_PALETTE + (position & ~1));
			u32 value = (x + y) & 0xFF;
			*data = position & 1 ? (*data & 0x00FF) | value << 8 : (*data & 0xFF00) | value;
		}
	}
	PVR(0x108) = 1;
	for(x = 0; x < 256; x++) {
		PVR(0x1000 + x * 4) = (x & 0x1F) << 11 | (x >> 2) << 5 | (0x1F - (x & 0x1F));
	}
}

static void draw_square(float x, float y, float size, float z, u32 color)
{
	ta_vertex(x, y + size, z, 0, 1, color, 0);
	ta_vertex(x, y, z, 0, 0, color, 0);
	ta_vertex(x + size, y + size, z, 1, 1, color, 0);
	ta_vertex(x + size, y, z, 1, 0, color, 1);
}

int main(void)
{
	u32 frame = 0;
	set_video_mode(640, 480);
	ta_init();
	write_textures();
	ta_background(0xFF000040, 0xFF404080);
	for(;;) {
		u32 picture = frame & 1 ? PICTURE_B : PICTURE_A;
		float move = (float)(frame & 127);

		ta_begin();
		//A triangle with a color in each corner
		ta_polygon(LIST_OPAQUE, 0, 0, 0, 0, 0);
		ta_vertex(100, 220, 0.5f, 0, 0, 0xFFFF0000, 0);
		ta_vertex(180, 40, 0.5f, 0, 0, 0xFF00FF00, 0);
		ta_vertex(260, 220, 0.5f, 0, 0, 0xFF0000FF, 1);
		//Textures: RGB565 (lines), 8 bits with a palette
		ta_polygon(LIST_OPAQUE, TEXTURE_RGB565, 1 << 27 | 1 << 26, 3, 3, 0);
		draw_square(300, 60, 128, 0.4f, 0xFFFFFFFF);
		ta_polygon(LIST_OPAQUE, TEXTURE_PALETTE, 6 << 27, 3, 3, 0);
		draw_square(460, 60, 128, 0.4f, 0xFFFFFFFF);
		//This one is in front of the others, and moves
		ta_polygon(LIST_OPAQUE, 0, 0, 0, 0, 0);
		draw_square(80 + move, 150, 60, 0.8f, 0xFFFFFF00);
		ta_end_list(INT_OPAQUE_DONE);

		//Transparency
		ta_polygon(LIST_TRANSLUCENT, 0, 0, 0, 0, 0);
		draw_square(260, 120, 100, 0.9f, 0x80FF00FF);
		ta_polygon(LIST_TRANSLUCENT, TEXTURE_ARGB4444, 2 << 27, 3, 3, 0);
		draw_square(100, 280, 128, 0.7f, 0xFFFFFFFF);
		ta_end_list(INT_TRANSLUCENT_DONE);

		//Pixels that are there or not
		ta_polygon(LIST_PUNCHTHROUGH, TEXTURE_ARGB1555, 0, 3, 3, 0);
		draw_square(300 + move, 300, 128, 0.6f, 0xFFFFFFFF);
		ta_end_list(INT_PUNCHTHROUGH_DONE);

		ta_render(picture);
		wait_interrupt(INT_VBLANK_IN);
		set_picture(picture, 640);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_PICTURE

//Written directly by the processor, without the 3D chip
int main(void)
{
	u32 frame = 0, x, y;
	volatile u16* picture = (volatile u16*)VRAM32;
	set_video_mode(320, 240);
	for(y = 0; y < 240; y++) {
		for(x = 0; x < 320; x++) {
			picture[y * 320 + x] = (x >> 4) << 11 | (y >> 2) << 5 | ((x ^ y) & 0x1F);
		}
	}
	for(;;) {
		wait_interrupt(INT_VBLANK_IN);
		//A white square that moves
		for(y = 100; y < 116; y++) {
			for(x = 0; x < 16; x++) {
				picture[y * 320 + ((frame + x) & 255) + 32] = 0xFFFF;
			}
		}
		RESULTS[0] = ++frame;
	}
}

#else

//---- The other programs show their results with squares: green is right, red is wrong ----

static void draw_results(u32 count, u32 good)
{
	volatile u16* picture = (volatile u16*)VRAM32;
	u32 i, x, y;
	for(i = 0; i < count; i++) {
		u16 color = good >> i & 1 ? 0x07E0 : 0xF800;
		for(y = 0; y < 12; y++) {
			for(x = 0; x < 12; x++) {
				picture[(16 + (i >> 4) * 16 + y) * 320 + 16 + (i & 15) * 16 + x] = color;
			}
		}
	}
}

static void init_picture(void)
{
	volatile u32* picture = (volatile u32*)VRAM32;
	u32 i;
	set_video_mode(320, 240);
	for(i = 0; i < 320 * 240 / 2; i++) {
		picture[i] = 0x00100010;
	}
}

#endif

#if TEST == TEST_INPUT

//RESULTS: [0] frames, [1] number of this block's writes, then for each port: 16 words:
//[0] functions of the controller, [1] its buttons and triggers, [2] its sticks, [3] functions of the device in slot 1, [4] in slot 2,
//[5] first word of the root block of the memory card, [6] result of the last write, [7] checksum of block 20, [8] and [10] date of the
//card, [11] result of the last vibration, [12] position that the light gun has seen
#define COMMAND_INFO 1
#define COMMAND_GET_CONDITION 9
#define COMMAND_READ_BLOCK 11
#define COMMAND_WRITE_BLOCK 12
#define COMMAND_FINISH_WRITE 13
#define COMMAND_SET_CONDITION 14

#define FUNCTION_CONTROLLER 0x01000000
#define FUNCTION_MEMORY_CARD 0x02000000
#define FUNCTION_CLOCK 0x08000000
#define FUNCTION_VIBRATION 0x00010000
#define FUNCTION_LIGHT_GUN 0x80000000

static u32 maple_send[64] __attribute__((aligned(32)));
static u32 maple_receive[256] __attribute__((aligned(32)));

//slot: 0: the controller, 1 or 2: what is in it. Returns the answer's code (0xFF: nothing is connected).
static u32 maple_command(u32 port, u32 slot, u32 command, const u32* data, u32 count)
{
	volatile u32* send = (volatile u32*)((u32)maple_send | 0xA0000000);
	volatile u32* receive = (volatile u32*)((u32)maple_receive | 0xA0000000);
	u32 i;
	receive[0] = 0xFFFFFFFF;
	send[0] = 0x80000000 | port << 16 | count;
	send[1] = (u32)maple_receive & 0x1FFFFFE0;
	send[2] = command | (port << 6 | (slot ? 1 << (slot - 1) : 0x20)) << 8 | (port << 6) << 16 | count << 24;
	for(i = 0; i < count; i++) {
		send[3 + i] = data[i];
	}
	REG32(0xA05F6C04) = (u32)maple_send & 0x1FFFFFE0;
	REG32(0xA05F6C18) = 1;
	while(REG32(0xA05F6C18) & 1) {
	}
	return receive[0] & 0xFF;
}

static u32 get_answer(u32 index)
{
	return ((volatile u32*)((u32)maple_receive | 0xA0000000))[1 + index];
}

static u32 get_block_address(u32 block, u32 phase)
{
	return (block & 0xFF) << 24 | (block >> 8) << 16 | phase << 8;
}

static u32 read_block(u32 port, u32 block, u32* data)
{
	u32 params[2], i;
	params[0] = FUNCTION_MEMORY_CARD;
	params[1] = get_block_address(block, 0);
	if(maple_command(port, 1, COMMAND_READ_BLOCK, params, 2) != 8) {
		return 0;
	}
	for(i = 0; i < 128; i++) {
		data[i] = get_answer(2 + i);
	}
	return 1;
}

static u32 write_block(u32 port, u32 block, const u32* data)
{
	u32 params[34], phase, i, answer;
	params[0] = FUNCTION_MEMORY_CARD;
	for(phase = 0; phase < 4; phase++) {
		params[1] = get_block_address(block, phase);
		for(i = 0; i < 32; i++) {
			params[2 + i] = data[phase * 32 + i];
		}
		answer = maple_command(port, 1, COMMAND_WRITE_BLOCK, params, 34);
		if(answer != 7) {
			return answer;
		}
	}
	params[1] = get_block_address(block, 4);
	return maple_command(port, 1, COMMAND_FINISH_WRITE, params, 2);
}

int main(void)
{
	static u32 block[128];
	u32 frame = 0, port, i;
	u32 previous[4] = { 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF };
	init_picture();
	REG32(0xA05F6C8C) = 0x6155404F;
	REG32(0xA05F6C10) = 0;
	REG32(0xA05F6C80) = 50000 << 16;
	REG32(0xA05F6C14) = 1;
	for(i = 0; i < 128; i++) {
		RESULTS[i] = 0;
	}

	for(;;) {
		u32 good = 0;
		wait_interrupt(INT_VBLANK_IN);
		for(port = 0; port < 4; port++) {
			volatile u32* results = RESULTS + 16 + port * 16;
			u32 function = maple_command(port, 0, COMMAND_INFO, 0, 0) == 5 ? get_answer(0) : 0;
			u32 slots[3], buttons;
			results[0] = function;
			for(i = 1; i <= 2; i++) {
				slots[i] = function && maple_command(port, i, COMMAND_INFO, 0, 0) == 5 ? get_answer(0) : 0;
				results[2 + i] = slots[i];
			}
			if(!function) {
				continue;
			}

			good |= 1 << port;
			//A controller, the arcade stick, a gun, or a mouse (0x00020000)
			i = function & FUNCTION_CONTROLLER ? FUNCTION_CONTROLLER : function;
			if(maple_command(port, 0, COMMAND_GET_CONDITION, &i, 1) != 8) {
				continue;
			}
			results[1] = get_answer(1);
			results[2] = get_answer(2);
			results[9] = get_answer(3);
			buttons = function & FUNCTION_CONTROLLER ? get_answer(1) & 0xFFFF : 0xFFFF;

			if(slots[1] & FUNCTION_MEMORY_CARD) {
				if(read_block(port, 255, block)) {
					results[5] = block[0];
				}
				//B: writes one block of the card, A: starts the vibration
				if(!(buttons & 2) && (previous[port] & 2)) {
					for(i = 0; i < 128; i++) {
						block[i] = 0x01010101 * (i & 0xFF) ^ port ^ RESULTS[1];
					}
					results[6] = write_block(port, 20, block);
					RESULTS[1]++;
				}
				if(read_block(port, 20, block)) {
					u32 sum = 0;
					for(i = 0; i < 128; i++) {
						sum = (sum << 1 | sum >> 31) + block[i];
					}
					results[7] = sum;
				}
				block[0] = FUNCTION_CLOCK;
				block[1] = 0;
				if(maple_command(port, 1, COMMAND_READ_BLOCK, block, 2) == 8) {
					results[8] = get_answer(1);
					results[10] = get_answer(2);
				}
			}
			if(!(buttons & 4) && (previous[port] & 4)) {
				for(i = 1; i <= 2; i++) {
					if(slots[i] & FUNCTION_VIBRATION) {
						block[0] = FUNCTION_VIBRATION;
						block[1] = 0x20267010;
						results[11] = maple_command(port, i, COMMAND_SET_CONDITION, block, 2);
					}
				}
			}
			previous[port] = buttons;

			if(function & FUNCTION_LIGHT_GUN) {
				//The bus is only for the gun during the next picture: the video chip keeps the position of the beam when the gun sees it
				volatile u32* send = (volatile u32*)((u32)maple_send | 0xA0000000);
				send[0] = 0x80000000 | port << 16 | 2 << 8;
				REG32(0xA05F6C04) = (u32)maple_send & 0x1FFFFFE0;
				REG32(0xA05F6C18) = 1;
				while(REG32(0xA05F6C18) & 1) {
				}
				results[12] = PVR(0xC4);
			}
		}
		draw_results(4, good);
		//The console's clock (seconds since 1950)
		RESULTS[2] = (REG32(0xA0710000) & 0xFFFF) << 16 | (REG32(0xA0710004) & 0xFFFF);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_SOUND

//The program of the sound processor (sound.s): one channel, and a counter at address 0x3000
static const u8 sound_program[] = {
#include "sound.inc"
};

#define WAVE 0x4000
#define COUNTER 0x3000

//Channel 0: 441 Hz on the left. The sound processor starts channel 1: 882 Hz on the right.
int main(void)
{
	u32 frame = 0, i;
	init_picture();
	SOUND_REG(0x2C00) = 1;
	for(i = 0; i < 64; i++) {
		SOUND_REG(i * 0x80) = 0x8000;
	}
	for(i = 0; i < 0x8000; i += 4) {
		REG32(SOUND_RAM + i) = 0;
	}
	for(i = 0; i < sizeof(sound_program); i += 4) {
		REG32(SOUND_RAM + i) = *(const u32*)(sound_program + i);
	}
	//Triangles: 100 samples, and 50
	for(i = 0; i < 150; i++) {
		u32 length = i < 100 ? 100 : 50, position = i < 100 ? i : i - 100;
		s32 level = position < length / 2 ? (s32)(position * 32000 / length) - 8000 : 24000 - (s32)(position * 32000 / length);
		REG16(SOUND_RAM + WAVE + i * 2) = (u16)level;
	}

	SOUND_REG(0x2800) = 0x000F;
	SOUND_REG(0x04) = WAVE;
	SOUND_REG(0x08) = 0;
	SOUND_REG(0x0C) = 100;
	SOUND_REG(0x10) = 0x1F;
	SOUND_REG(0x14) = 0x1F;
	SOUND_REG(0x18) = 0;
	SOUND_REG(0x1C) = 0;
	SOUND_REG(0x20) = 0;
	SOUND_REG(0x24) = 0x0F1F;
	SOUND_REG(0x28) = 0x0024;
	SOUND_REG(0x00) = 0xC200;
	SOUND_REG(0x2C00) = 0;
	for(;;) {
		wait_interrupt(INT_VBLANK_IN);
		RESULTS[1] = REG32(SOUND_RAM + COUNTER);
		draw_results(1, RESULTS[1] > 0);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_DISC

//RESULTS: [0] frames, [1] number of tests, [2] tests that were right, [3] status of the drive and [4] type of the disc,
//[5] number of the disc, [6] number of times that a disc was read, from [16]: list of the tracks (number of tracks, first ones)
#define GDROM_FUNCTION (*(u32 (**)(u32, void*, u32, u32))0x8C0000BC)

#define GD_READ_PIO 16
#define GD_READ_DMA 17
#define GD_GET_TOC 19
#define GD_PLAY_TRACKS 20
#define GD_INIT 24
#define GD_GET_POSITION 36

static u8 buffer[0x20000] __attribute__((aligned(32)));
static u32 toc[2][102] __attribute__((aligned(32)));

static u32 gd_command(u32 command, u32 a, u32 b, u32 c, u32 d)
{
	u32 params[4], status[4], id, result;
	params[0] = a;
	params[1] = b;
	params[2] = c;
	params[3] = d;
	id = GDROM_FUNCTION(command, params, 0, 0);
	if(!id) {
		return 0;
	}
	do {
		GDROM_FUNCTION(0, 0, 0, 2);
		result = GDROM_FUNCTION(id, status, 0, 1);
	} while(result == 1);
	return result == 2;
}

static u32 read_sectors(u32 command, u32 position, u32 count, void* data)
{
	u32 i;
	u32 address = (u32)data;
	if(command == GD_READ_DMA) {
		//The processor's cache doesn't see this kind of read
		for(i = 0; i < count * 2048; i += 32) {
			__asm__ volatile("ocbi @%0" : : "r"(address + i) : "memory");
		}
		address &= 0x1FFFFFFF;
	}
	return gd_command(command, position, count, address, 0);
}

//Doesn't ask for the state of the command while the drive works: the end of a DMA is an interrupt
static u32 read_with_interrupt(u32 position, u32 count, void* data)
{
	u32 params[4], status[4], id, i;
	params[0] = position;
	params[1] = count;
	params[2] = (u32)data & 0x1FFFFFFF;
	params[3] = 0;
	INTERRUPTS = INT_DISC_DMA_DONE;
	id = GDROM_FUNCTION(GD_READ_DMA, params, 0, 0);
	GDROM_FUNCTION(0, 0, 0, 2);
	for(i = 0; i < 1000000 && !(INTERRUPTS & INT_DISC_DMA_DONE); i++) {
	}
	return (INTERRUPTS & INT_DISC_DMA_DONE) && GDROM_FUNCTION(id, status, 0, 1) == 2 && status[2] == count * 2048;
}

static u32 get_big_endian(const u8* data)
{
	return data[0] << 24 | data[1] << 16 | data[2] << 8 | data[3];
}

//Each sector of the file is different (see build.py)
static u32 check_data(u32 first, u32 count, const u8* data)
{
	u32 sector, i;
	const u16* values = (const u16*)data;
	for(sector = first; sector < first + count; sector++) {
		for(i = 0; i < 1024; i++) {
			if(*(values++) != ((sector * 0x101 + i * 7) & 0xFFFF)) {
				return 0;
			}
		}
	}
	return 1;
}

static u32 test_count, good_tests;

static void add_result(u32 good)
{
	good_tests |= (good ? 1 : 0) << test_count;
	test_count++;
	RESULTS[1] = test_count;
	RESULTS[2] = good_tests;
	draw_results(test_count, good_tests);
}

static void test_disc(void)
{
	static const char name[] = "DATA.BIN;1";
	u32 data_track = 0, music_track = 0, i, area, file = 0, length = 0, position;

	test_count = 0;
	good_tests = 0;
	//1: the drive
	add_result(gd_command(GD_INIT, 0, 0, 0, 0));

	//2: list of the tracks. GD-ROMs have two parts: the music and the files are in the second one.
	for(i = 0; i < 102; i++) {
		toc[0][i] = toc[1][i] = 0xFFFFFFFF;
	}
	area = RESULTS[4] == 0x80 ? 1 : 0;
	add_result(gd_command(GD_GET_TOC, 0, (u32)toc[0], 0, 0) && (!area || gd_command(GD_GET_TOC, 1, (u32)toc[1], 0, 0)));
	for(i = 0; i < 99; i++) {
		if(toc[area][i] != 0xFFFFFFFF) {
			if(toc[area][i] >> 28 == 4) {
				data_track = area ? (data_track ? data_track : i + 1) : i + 1;
			} else {
				music_track = i + 1;
			}
		}
	}
	for(i = 0; i < 6; i++) {
		RESULTS[16 + i] = toc[i < 2 && area ? 0 : area][i];
	}
	RESULTS[22] = toc[area][99];
	RESULTS[23] = toc[area][100];
	RESULTS[24] = toc[area][101];

	//3: the header of the disc
	position = toc[area][data_track - 1] & 0xFFFFFF;
	add_result(read_sectors(GD_READ_PIO, position, 1, buffer) && buffer[0] == 'S' && buffer[5] == 'S' && buffer[15] == ' ');
	RESULTS[5] = buffer[0x2B];

	//4: the list of the files
	add_result(read_sectors(GD_READ_PIO, position + 16, 1, buffer) && buffer[0] == 1 && buffer[1] == 'C' && buffer[5] == '1');
	add_result(read_sectors(GD_READ_PIO, get_big_endian(buffer + 156 + 6) + 150, 1, buffer));
	for(position = 0; position < 2048 && buffer[position]; position += buffer[position]) {
		for(i = 0; name[i] && buffer[position + 33 + i] == (u8)name[i]; i++) {
		}
		if(!name[i]) {
			file = get_big_endian(buffer + position + 6) + 150;
			length = get_big_endian(buffer + position + 14) / 2048;
		}
	}
	add_result(file != 0);

	//5: the contents of the file, with both ways to read
	add_result(read_sectors(GD_READ_PIO, file, 1, buffer) && check_data(0, 1, buffer));
	add_result(read_sectors(GD_READ_PIO, file + 37, 20, buffer) && check_data(37, 20, buffer));
	add_result(read_sectors(GD_READ_DMA, file, 64, buffer) && check_data(0, 64, buffer));
	add_result(read_sectors(GD_READ_DMA, file + length - 50, 50, buffer) && check_data(length - 50, 50, buffer));
	add_result(read_with_interrupt(file + 11, 7, buffer) && check_data(11, 7, (const u8*)((u32)buffer | 0xA0000000)));

	//6: music
	add_result(music_track && gd_command(GD_PLAY_TRACKS, music_track, music_track, 15, 0));
	RESULTS[6]++;
}

int main(void)
{
	u32 frame = 0, status[2], changed = 1;
	init_picture();
	RESULTS[6] = 0;
	//The two channels of the disc's music
	SOUND_REG(0x2800) = 0x000F;
	SOUND_REG(0x2040) = 0x0F1F;
	SOUND_REG(0x2044) = 0x0F0F;
	GDROM_FUNCTION(0, 0, 0, 3);
	for(;;) {
		GDROM_FUNCTION((u32)status, 0, 0, 4);
		RESULTS[3] = status[0];
		RESULTS[4] = status[1];
		if(status[0] == 6 || status[0] == 7) {
			//The drive is open, or empty
			changed = 1;
			RESULTS[2] = 0;
		} else if(changed && status[0] != 0) {
			changed = 0;
			test_disc();
		}
		wait_interrupt(INT_VBLANK_IN);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_MEMORY

//Counters in each memory, used by the checks of the memory viewer, the frozen bytes and the cheats. RESULTS: [0] frames, from [8]: what
//the program read in each of them.
#define COUNTER_COUNT 6

static u32 cached_counter[4] __attribute__((aligned(32)));

int main(void)
{
	static volatile u32* const counters[COUNTER_COUNT] = {
		(volatile u32*)0x8C300000, //Work RAM, through the cache
		(volatile u32*)0xAC300020, //Work RAM
		(volatile u32*)0xA4500000, //Video RAM, 64-bit addresses
		(volatile u32*)0xA5380004, //Video RAM, 32-bit addresses
		(volatile u32*)0xA0901000, //Sound RAM
		(volatile u32*)0x8C300040 //Written with bytes
	};
	u32 frame = 0, i;
	init_picture();
	for(i = 0; i < COUNTER_COUNT; i++) {
		*counters[i] = 0x01020300 + i * 0x10;
	}
	for(;;) {
		wait_interrupt(INT_VBLANK_IN);
		for(i = 0; i < COUNTER_COUNT; i++) {
			RESULTS[8 + i] = *counters[i];
			if(i < COUNTER_COUNT - 1) {
				(*counters[i])++;
			} else {
				(*(volatile u8*)counters[i])++;
				((volatile u8*)counters[i])[3]--;
			}
		}
		cached_counter[0]++;
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_DEBUG

//debug.s: what the debugger's tests use. Its memory:
//8C230000: counter of the loops, results of its functions
//8C230010: number of calls of the same function in each loop, 14: number of frames, 18: period of the timer (0: off), set by the tests
#define DEBUG_DATA ((volatile u32*)0x8C230000)

static const u8 sound_program[] = {
#include "debug_sound.inc"
};

extern const u32 debug_labels[];
extern const u8 debug_vectors[];
void debug_addresses(void);
void debug_loop(void);

void debug_update(void)
{
	static u32 period = 0;
	if(DEBUG_DATA[6] != period) {
		period = DEBUG_DATA[6];
		REG8(0xFFD80004) &= ~1;
		REG16(0xFFD80010) = 0x20;
		REG32(0xFFD80008) = period;
		REG32(0xFFD8000C) = period;
		if(period) {
			REG8(0xFFD80004) |= 1;
		}
	}
}

int main(void)
{
	u32 i;
	set_video_mode(640, 480);
	for(i = 0; i < 0x1000; i++) {
		DEBUG_DATA[i] = 0;
	}
	DEBUG_DATA[4] = 3;
	for(i = 0; debug_labels[i]; i++) {
		RESULTS[32 + i] = debug_labels[i] & 0x1FFFFFFF;
	}

	//Store queues: to the work RAM
	REG32(0xFF000038) = 0x0C;
	REG32(0xFF00003C) = 0x0C;
	debug_addresses();

	//Sound processor
	SOUND_REG(0x2C00) = 1;
	for(i = 0; i < 0x4000; i += 4) {
		REG32(SOUND_RAM + i) = 0;
	}
	for(i = 0; i < sizeof(sound_program); i += 4) {
		REG32(SOUND_RAM + i) = *(const u32*)(sound_program + i);
	}
	SOUND_REG(0x2C00) = 0;

	//Interrupts: start of the vertical blank (level 6), timer 0 (level 5)
	__asm__ volatile("ldc %0, vbr" : : "r"(debug_vectors));
	INTERRUPTS = 0xFFFFFFFF;
	REG32(0xA05F6930) = INT_VBLANK_IN;
	REG16(0xFFD00004) = 0x5000;
	__asm__ volatile("ldc %0, sr" : : "r"(0x40000000));
	RESULTS[0] = 1;
	debug_loop();
	return 0;
}

#elif TEST == TEST_MMU

//mmu.s: virtual memory, like in the games made with Windows CE.
//At 00100000: 512 KB for each of 2 processes. Their pages of 4 KB are in another order in the work RAM (8C300000 and 8C380000), and the
//program's own exception handler adds them to the processor's table when they are missing.
//At 02000000: 64 KB, in tables like those of Windows CE. The engine reads these tables by itself.
#define VIRTUAL 0x00100000
#define PAGES 0xAC300000
#define VIRTUAL_CE 0x02000000
#define PAGES_CE 0xAC2F0000
#define TABLES 0xAC2E0000
#define PAGE_FLAGS 0x174 //See mmu.s

#define PTEH REG32(0xFF000000)
#define PTEL REG32(0xFF000004)
#define TTB REG32(0xFF000008)
#define MMUCR REG32(0xFF000010)

#define DATA (VIRTUAL + 0x20000)
#define STACK (VIRTUAL + 0x7F000)
#define FUNCTION (VIRTUAL + 0x13100)
#define FUNCTION_CE (VIRTUAL_CE + 0x8100)
#define STEP 0x3004

#define FRAMES RESULTS[1]
#define ERRORS RESULTS[5]

extern const u8 mmu_code[];
extern const u8 mmu_function[];
extern const u8 mmu_code_end[];
extern const u8 mmu_vectors[];
extern const u32 mmu_labels[];
u32 mmu_run(u32 code, u32 data, u32 stack, u32 function);

//Place of a virtual address in the work RAM
static u32 get_address(u32 address, u32 process)
{
	if(address >= VIRTUAL_CE) {
		return PAGES_CE | ((address & 0xF000) ^ 0x3000) | (address & 0xFFF);
	}
	return PAGES | process << 19 | ((address & 0x7F000) ^ 0x5000) | (address & 0xFFF);
}

static void copy_code(u32 address, const u8* start, u32 process)
{
	for(; start < mmu_code_end; start += 2, address += 2) {
		REG16(get_address(address, process)) = *(const u16*)start;
	}
}

static void expect(u32 address, u32 process, u32 value)
{
	if(REG32(get_address(address, process)) != value) {
		ERRORS++;
	}
}

//What mmu_code must do, calculated without virtual addresses
static void run_code(u32 code, u32 data, u32 function, u32 process)
{
	u32 sums[12], sum = 0, address = data, result, i;
	for(i = 0; i < 12; i++, address += STEP) {
		sum += REG32(get_address(address, process));
		sums[i] = sum;
	}
	u32 value = 0x11000011 | REG8(get_address(address + 6, process)) << 16;
	u32 first = REG8(get_address(address + 1, process)) | 0x41;
	sum += (s8)REG8(get_address(address + 5, process)) + (s16)REG16(get_address(address + 6, process)) + value;

	result = mmu_run(code, data, STACK, function);
	RESULTS[6] = result;
	if(result != (((sum * 2 + 1) * 2) ^ 0x12345678) + 3) {
		ERRORS++;
	}

	for(i = 0; i < 11; i++) {
		expect(data + i * STEP + 8, process, sums[i]);
	}
	for(i = 0; i < 4; i++) {
		expect(address - 16 + i * 4, process, i);
	}
	expect(address + 4, process, value);
	if(REG8(get_address(address + 1, process)) != first) {
		ERRORS++;
	}
	address += STEP - 16;
	expect(address, process, sum);
	address += STEP + 8;
	expect(address, process, sum);
	expect(address + 4, process, sum);
	expect(address + STEP + 8, process, sum * 2 + 1);
}

int main(void)
{
	//The engine recognizes Windows CE with this text. (This program doesn't start at 8C010000, like the others: the text would be in it)
	static const char name[] = "SH-4 Kernel";
	u32 i, loops = 0, frame, code;
	for(i = 0; name[i]; i++) {
		REG16(0xAC0110A8 + i * 2) = name[i];
	}
	set_video_mode(640, 480);
	for(i = 0; i < 64; i++) {
		RESULTS[i] = 0;
	}
	for(i = 0; i < 0x4000; i += 4) {
		REG32(TABLES + i) = 0;
	}
	for(i = 0; i < 0x3A000; i += 4) {
		REG32(get_address(DATA + i, 0)) = i * 0x01000193 + 0x811C9DC5;
		REG32(get_address(DATA + i, 1)) = i * 0x01000193 + 0x12345678;
	}
	for(i = 0; i < 0x8000; i += 4) {
		REG32(get_address(VIRTUAL_CE + i, 0)) = i * 0x01000193;
	}

	//The code: the end of its first page is after the jump before code_page_end
	code = VIRTUAL + 0x11000 - mmu_labels[3];
	for(i = 0; i < 2; i++) {
		copy_code(code, mmu_code, i);
		copy_code(FUNCTION, mmu_function, i);
	}
	copy_code(FUNCTION_CE, mmu_function, 0);
	for(i = 0; mmu_labels[i]; i++) {
		u32 address = i == 7 ? FUNCTION : code + mmu_labels[i];
		RESULTS[32 + i] = address;
		RESULTS[48 + i] = get_address(address, 0) & 0x1FFFFFFF;
	}

	//Windows CE: groups of 32 MB, blocks of 64 KB, pages
	REG32(TABLES) = TABLES + 0x1000;
	REG32(TABLES + 4) = TABLES + 0x2000;
	REG32(TABLES + 0x2000) = TABLES + 0x3000;
	REG32(TABLES + 0x3000) = 1;
	for(i = 0; i < 16; i++) {
		REG32(TABLES + 0x300C + i * 4) = ((get_address(VIRTUAL_CE + i * 0x1000, 0) & 0x1FFFF000) | PAGE_FLAGS) + 1;
	}
	TTB = TABLES;
	__asm__ volatile("ldc %0, r4_bank" : : "r"(TABLES));
	__asm__ volatile("ldc %0, vbr" : : "r"(mmu_vectors));

	//Virtual memory on, with an empty table, then its first page
	MMUCR = 5;
	PTEH = VIRTUAL;
	PTEL = (get_address(VIRTUAL, 0) & 0x1FFFF000) | PAGE_FLAGS;
	__asm__ volatile("ldtlb\n\tnop\n\tnop");

	INTERRUPTS = 0xFFFFFFFF;
	REG32(0xA05F6930) = INT_VBLANK_IN;
	__asm__ volatile("ldc %0, sr" : : "r"(0x40000000));

	for(;;) {
		frame = FRAMES;
		for(i = 0; i < 16; i++, loops++) {
			u32 process = loops & 1;
			PTEH = process;
			run_code(code, DATA + (loops & 15) * 0x1010, loops & 2 ? FUNCTION_CE : FUNCTION, process);

			u32 address = VIRTUAL_CE + ((loops * 0x1234) & 0x7FFC);
			u32 value = REG32(get_address(address, 0));
			if(REG32(address) != value) {
				ERRORS++;
			}
			REG32(address) = value + loops;
			expect(address, 0, value + loops);
		}
		//Empty the processor's table
		if((loops & 0x30) == 0x30) {
			MMUCR = 5;
		}
		RESULTS[0] = loops;
		while(FRAMES == frame) {
		}
	}
}

#elif TEST == TEST_SPEED

//In each frame: work for 8 ms (100,000 clocks of the timer), then wait for the next frame, then a loop that only counts.
//RESULTS: [0] frames, [1] how much work was done, [2] clocks of the timer between the last 2 frames, [3] number of times that the timer
//went back, [4] number of times that the waiting loop has run, [5] clocks that the loop that counts to 10000 has needed
#define TIMER_START REG8(0xFFD80004)
#define TIMER_RELOAD REG32(0xFFD80008)
#define TIMER REG32(0xFFD8000C)
#define TIMER_CONTROL REG16(0xFFD80010)

#define WORK_CLOCKS 100000

static u32 previous_time, errors;

static u32 get_time(void)
{
	//The timer counts down
	u32 time = 0xFFFFFFFF - TIMER;
	if(time < previous_time) {
		errors++;
	}
	previous_time = time;
	return time;
}

static u32 wait_frame(void)
{
	u32 count = 0, value;
	__asm__ volatile(
		"1:	mov.l	@%2, %1\n"
		"	add	#1, %0\n"
		"	tst	%3, %1\n"
		"	bt	1b\n"
		: "+r"(count), "=&r"(value) : "r"(&INTERRUPTS), "r"(INT_VBLANK_IN) : "t");
	INTERRUPTS = INT_VBLANK_IN;
	return count;
}

static void count_down(u32 count)
{
	__asm__ volatile(
		"1:	nop\n"
		"	dt	%0\n"
		"	bf	1b\n"
		: "+r"(count) : : "t");
}

int main(void)
{
	static volatile u32 values[16];
	u32 frame = 0, start, last;
	init_picture();
	TIMER_START = 0;
	TIMER_CONTROL = 0;
	TIMER_RELOAD = 0xFFFFFFFF;
	TIMER = 0xFFFFFFFF;
	TIMER_START = 1;
	last = get_time();
	for(;;) {
		u32 i, work = 0, waits, now;
		start = get_time();
		do {
			for(i = 0; i < 16; i++) {
				values[i] = values[(i + 5) & 15] * 3 + i;
			}
			work++;
		} while(get_time() - start < WORK_CLOCKS);
		waits = wait_frame();
		now = get_time();

		RESULTS[1] = work;
		RESULTS[2] = now - last;
		RESULTS[3] = errors;
		RESULTS[4] = waits;
		last = now;

		start = get_time();
		count_down(10000);
		RESULTS[5] = get_time() - start;
		draw_results(1, errors == 0);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_TLB

//tlb.s: virtual memory, like in the programs made with KallistiOS: only the 64 entries of the processor's table count.
//RESULTS: [0] frames, [1] number of tests, [2] tests that were right in all the frames, [3] store queues that went to another address,
//[4] pages that were missing, [5] exceptions, [6] the last one, [7] its address
#define PTEH REG32(0xFF000000)
#define PTEL REG32(0xFF000004)
#define TEA REG32(0xFF00000C)
#define MMUCR REG32(0xFF000010)
#define EXPEVT REG32(0xFF000024)
#define TABLE_DATA(entry) REG32(0xF7000000 | (entry) << 8)
//Changes the entry of an address, and not one with a number
#define TABLE_SEARCH REG32(0xF6000080)

//MMUCR
#define TABLE_ON 1
#define TABLE_CLEAR 4
#define QUEUES_PRIVILEGED 0x200
#define NEXT_ENTRY(entry) ((entry) << 10)
#define FIRST_FIXED_ENTRY(entry) ((entry) << 18)

//Pages
#define PAGE_VALID 0x100
#define PAGE_1K 0
#define PAGE_4K 0x10
#define PAGE_64K 0x80
#define PAGE_1M 0x90
#define PAGE_READ 0
#define PAGE_WRITE 0x20
#define PAGE_USER_WRITE 0x60
#define PAGE_CHANGED 4
#define PAGE_SHARED 2
#define PAGE_NORMAL (PAGE_WRITE | PAGE_CHANGED)

#define EVENT_MISS_READ 0x40
#define EVENT_MISS_WRITE 0x60
#define EVENT_FIRST_WRITE 0x80
#define EVENT_PROTECTION_READ 0xA0
#define EVENT_PROTECTION_WRITE 0xC0
#define EVENT_ADDRESS_READ 0xE0
#define EVENT_ADDRESS_WRITE 0x100
#define EVENT_TRAPA 0x160

//The entries from this one always stay in the table. The others are for the pages that are added when they are missing.
#define FIRST_FIXED 40
#define ENTRY_QUEUE_A 62
#define ENTRY_QUEUE_B 63

#define MEMORY 0x0C400000
#define BIG_PAGE 0x02000000
#define MEDIUM_PAGE 0x02100000
#define SMALL_PAGE 0x02200000
#define TINY_PAGES 0x02201000
#define READ_ONLY_PAGE 0x02300000
#define NEW_PAGE 0x02301000
#define PROCESS_PAGE 0x02302000
#define USER_CODE_PAGE 0x02303000
#define HIGH_PAGE 0xC2304000
#define MISSING_PAGES 0x10000000
#define MISSING_PAGE_COUNT 100
#define NOTHING 0x30000000

//The table is only emptied and turned off in the first frames. KallistiOS never does it: more than 150000 changes of the table come after this.
#define FRAMES_WITH_NEW_TABLE 8

#define ADDED_PAGES RESULTS[4]
#define EXCEPTIONS RESULTS[5]
#define LAST_EVENT RESULTS[6]
#define LAST_ADDRESS RESULTS[7]

extern const u8 tlb_vectors[];
extern const u16 user_code[], user_code_end[];
extern const u32 resume_address;
u32 run_user(u32 code, u32 address);

static u32 test_count, good_tests;

static void add_result(u32 good)
{
	good_tests |= (good ? 1 : 0) << test_count;
	test_count++;
}

//---- Table ----

static u32 get_missing_page(u32 address)
{
	u32 index = (address - MISSING_PAGES) >> 12;
	return 0x0C600000 + ((index * 37 + 5) & 0x7F) * 0x1000;
}

void handle_miss(void)
{
	u32 address = TEA;
	if(address - MISSING_PAGES < MISSING_PAGE_COUNT * 0x1000) {
		//The exception has already changed PTEH
		PTEL = get_missing_page(address) | PAGE_VALID | PAGE_4K | PAGE_NORMAL | PAGE_SHARED;
		__asm__ volatile("ldtlb");
		ADDED_PAGES++;
	} else {
		u32 pc;
		EXCEPTIONS++;
		LAST_EVENT = EXPEVT;
		LAST_ADDRESS = address;
		__asm__ volatile("stc spc, %0" : "=r"(pc));
		__asm__ volatile("ldc %0, spc" : : "r"(pc + 2));
	}
}

void handle_exception(void)
{
	u32 event = EXPEVT, pc, mode;
	EXCEPTIONS++;
	LAST_EVENT = event;
	LAST_ADDRESS = TEA;
	__asm__ volatile("stc spc, %0" : "=r"(pc));
	if(event == EVENT_TRAPA) {
		//The end of user_code
		__asm__ volatile("stc ssr, %0" : "=r"(mode));
		__asm__ volatile("ldc %0, ssr" : : "r"(mode | 0x40000000));
		pc = resume_address;
	} else if(event == EVENT_FIRST_WRITE) {
		//The page can be written from now on, and the instruction runs again
		TABLE_SEARCH = (TEA & 0xFFFFFC00) | (PTEH & 0xFF) | 0x300;
	} else {
		pc += 2;
	}
	__asm__ volatile("ldc %0, spc" : : "r"(pc));
}

static void set_page(u32 entry, u32 address, u32 target, u32 flags, u32 process)
{
	u32 control = MMUCR;
	MMUCR = (control & ~NEXT_ENTRY(63)) | NEXT_ENTRY(entry);
	PTEH = address | process;
	PTEL = target | flags | PAGE_VALID;
	__asm__ volatile("ldtlb\n\tnop\n\tnop");
	MMUCR = control;
	PTEH = 0;
}

//---- Accesses: an exception leaves out the instruction ----

static u32 read32(u32 address)
{
	u32 value = 0;
	__asm__ volatile("mov.l @%1, %0" : "+r"(value) : "r"(address) : "memory");
	return value;
}

static u32 read16(u32 address)
{
	u32 value = 0;
	__asm__ volatile("mov.w @%1, %0" : "+r"(value) : "r"(address) : "memory");
	return value & 0xFFFF;
}

static void write32(u32 address, u32 value)
{
	__asm__ volatile("mov.l %0, @%1" : : "r"(value), "r"(address) : "memory");
}

static void write16(u32 address, u32 value)
{
	__asm__ volatile("mov.w %0, @%1" : : "r"(value), "r"(address) : "memory");
}

static u32 read_memory(u32 address)
{
	return REG32(0xA0000000 | address);
}

static u32 has_event(u32 count, u32 event, u32 address)
{
	return EXCEPTIONS == count + 1 && LAST_EVENT == event && LAST_ADDRESS == address;
}

//The recompiler translates this function when there is no virtual memory yet, then it's used for virtual addresses
static __attribute__((noinline)) void copy_words(u32 target, u32 source, u32 count)
{
	u32 i;
	for(i = 0; i < count; i++) {
		REG32(target + i * 4) = REG32(source + i * 4);
	}
}

static void set_queues(u32 target)
{
	//Like mmu_set_sq_addr of KallistiOS: 2 MB
	TABLE_DATA(ENTRY_QUEUE_A) = (target & 0x1FF00000) | PAGE_VALID | PAGE_1M | PAGE_USER_WRITE | 8 | PAGE_CHANGED;
	TABLE_DATA(ENTRY_QUEUE_B) = ((target & 0x1FF00000) + 0x100000) | PAGE_VALID | PAGE_1M | PAGE_USER_WRITE | 8 | PAGE_CHANGED;
}

static u32 send_queue(u32 target, u32 value)
{
	volatile u32* queue = (volatile u32*)(0xE0000000 | (target & 0xFFFE0));
	u32 i;
	set_queues(target);
	for(i = 0; i < 8; i++) {
		queue[i] = value + i;
	}
	__asm__ volatile("pref @%0" : : "r"(queue) : "memory");
	return read_memory(target) == value && read_memory(target + 28) == value + 7;
}

//---- Tests ----

static void set_fixed_pages(u32 clear)
{
	MMUCR = FIRST_FIXED_ENTRY(FIRST_FIXED) | QUEUES_PRIVILEGED | clear | TABLE_ON;
	set_page(ENTRY_QUEUE_A, 0xE0000000, 0, PAGE_1M | PAGE_NORMAL, 0);
	set_page(ENTRY_QUEUE_B, 0xE0100000, 0x00100000, PAGE_1M | PAGE_NORMAL, 0);
	set_page(61, BIG_PAGE, MEMORY, PAGE_1M | PAGE_NORMAL, 0);
	set_page(60, MEDIUM_PAGE, MEMORY + 0x110000, PAGE_64K | PAGE_NORMAL, 0);
	set_page(59, SMALL_PAGE, MEMORY + 0x123000, PAGE_4K | PAGE_NORMAL, 0);
	//4 pages of 1 KB: in the other order
	set_page(58, TINY_PAGES, MEMORY + 0x124C00, PAGE_1K | PAGE_NORMAL, 0);
	set_page(57, TINY_PAGES + 0x400, MEMORY + 0x124800, PAGE_1K | PAGE_NORMAL, 0);
	set_page(56, TINY_PAGES + 0x800, MEMORY + 0x124400, PAGE_1K | PAGE_NORMAL, 0);
	set_page(55, TINY_PAGES + 0xC00, MEMORY + 0x124000, PAGE_1K | PAGE_NORMAL, 0);
	set_page(54, READ_ONLY_PAGE, MEMORY + 0x125000, PAGE_4K | PAGE_READ | PAGE_CHANGED, 0);
	set_page(53, NEW_PAGE, MEMORY + 0x126000, PAGE_4K | PAGE_WRITE, 0);
	set_page(52, PROCESS_PAGE, MEMORY + 0x127000, PAGE_4K | PAGE_NORMAL, 1);
	set_page(51, PROCESS_PAGE, MEMORY + 0x128000, PAGE_4K | PAGE_NORMAL, 2);
	set_page(50, USER_CODE_PAGE, MEMORY + 0x129000, PAGE_4K | PAGE_USER_WRITE | PAGE_CHANGED, 0);
	set_page(49, HIGH_PAGE, MEMORY + 0x12A000, PAGE_4K | PAGE_NORMAL, 0);
}

static void run_tests(u32 seed, u32 new_table)
{
	u32 i, sum, value, count, errors;
	test_count = 0;
	good_tests = 0;
	RESULTS[64 + (seed & 7)] = seed;

	//0: without virtual memory (or with real addresses)
	copy_words(0xAC000000 | (MEMORY + 0x130000), 0xAC200100, 8);
	add_result(read_memory(MEMORY + 0x130000 + (seed & 7) * 4) == seed);

	//1: the same function, with virtual addresses
	set_fixed_pages(new_table ? TABLE_CLEAR : 0);
	write32(BIG_PAGE + 0x4000, seed * 3);
	copy_words(MEDIUM_PAGE + 0x8000, BIG_PAGE + 0x4000, 8);
	add_result(read_memory(MEMORY + 0x4000) == seed * 3 && read_memory(MEMORY + 0x118000) == seed * 3);

	//2: pages of all sizes
	errors = 0;
	for(i = 0; i < 0x1000; i += 0x3FC) {
		write32(SMALL_PAGE + i, seed + i);
		write32(TINY_PAGES + i, seed ^ i);
	}
	for(i = 0; i < 0x1000; i += 0x3FC) {
		errors += read_memory(MEMORY + 0x123000 + i) != seed + i || read_memory(MEMORY + 0x124000 + (i ^ 0xC00)) != (seed ^ i);
		errors += read32(SMALL_PAGE + i) != seed + i || read32(TINY_PAGES + i) != (seed ^ i);
	}
	add_result(errors == 0);

	//3: the same address, then another page in the same entry, with LDTLB and with the memory of the table
	write32(0xAC000000 | (MEMORY + 0x131000), seed + 1);
	write32(0xAC000000 | (MEMORY + 0x132000), seed + 2);
	value = read32(SMALL_PAGE) == seed;
	set_page(59, SMALL_PAGE, MEMORY + 0x131000, PAGE_4K | PAGE_NORMAL, 0);
	value += read32(SMALL_PAGE) == seed + 1;
	TABLE_DATA(59) = (MEMORY + 0x132000) | PAGE_VALID | PAGE_4K | PAGE_NORMAL;
	value += read32(SMALL_PAGE) == seed + 2;
	add_result(value == 3);

	//4: more missing pages than places in the table, two times. The fixed pages stay.
	count = ADDED_PAGES;
	sum = 0;
	for(i = 0; i < MISSING_PAGE_COUNT * 2; i++) {
		u32 address = MISSING_PAGES + (i % MISSING_PAGE_COUNT) * 0x1000 + (i & 0x3FF) * 4;
		write32(address, seed + i);
		sum += read_memory(get_missing_page(address) + (address & 0xFFF)) == seed + i && read32(address) == seed + i;
	}
	add_result(sum == MISSING_PAGE_COUNT * 2 && ADDED_PAGES == count + MISSING_PAGE_COUNT * 2 && read32(BIG_PAGE + 0x4000) == seed * 3);

	//5, 6: no page
	count = EXCEPTIONS;
	add_result(read32(NOTHING + 0x10) == 0 && has_event(count, EVENT_MISS_READ, NOTHING + 0x10));
	count = EXCEPTIONS;
	write32(NOTHING + 0x20, 1);
	add_result(has_event(count, EVENT_MISS_WRITE, NOTHING + 0x20));

	//7: a page that can only be read. The first access is allowed, and must not allow the next ones.
	write32(0xAC000000 | (MEMORY + 0x125040), seed);
	count = EXCEPTIONS;
	value = read32(READ_ONLY_PAGE + 0x40) == seed && EXCEPTIONS == count;
	write32(READ_ONLY_PAGE + 0x40, 0);
	add_result(value && has_event(count, EVENT_PROTECTION_WRITE, READ_ONLY_PAGE + 0x40) && read_memory(MEMORY + 0x125040) == seed);

	//8: the first write to a page: one exception, then the page is normal
	count = EXCEPTIONS;
	value = read32(NEW_PAGE + 0x80) != seed + 5 && EXCEPTIONS == count;
	write32(NEW_PAGE + 0x80, seed + 5);
	value += has_event(count, EVENT_FIRST_WRITE, NEW_PAGE + 0x80);
	write32(NEW_PAGE + 0x84, seed + 6);
	add_result(value == 2 && EXCEPTIONS == count + 1 && read_memory(MEMORY + 0x126080) == seed + 5 && read_memory(MEMORY + 0x126084) == seed + 6);

	//9 to 12: addresses that aren't a multiple of the size, with and without a page
	count = EXCEPTIONS;
	add_result(read32(BIG_PAGE + 0x4001) == 0 && has_event(count, EVENT_ADDRESS_READ, BIG_PAGE + 0x4001));
	count = EXCEPTIONS;
	add_result(read16(BIG_PAGE + 0x4003) == 0 && has_event(count, EVENT_ADDRESS_READ, BIG_PAGE + 0x4003));
	count = EXCEPTIONS;
	write32(BIG_PAGE + 0x4002, 0);
	add_result(has_event(count, EVENT_ADDRESS_WRITE, BIG_PAGE + 0x4002) && read_memory(MEMORY + 0x4000) == seed * 3);
	count = EXCEPTIONS;
	write16(0xAC000001 | MEMORY, 0);
	add_result(has_event(count, EVENT_ADDRESS_WRITE, 0xAC000001 | MEMORY));

	//13: 2 processes with the same address
	write32(0xAC000000 | (MEMORY + 0x127000), seed + 7);
	write32(0xAC000000 | (MEMORY + 0x128000), seed + 8);
	PTEH = 1;
	value = read32(PROCESS_PAGE) == seed + 7;
	PTEH = 2;
	value += read32(PROCESS_PAGE) == seed + 8;
	PTEH = 1;
	value += read32(PROCESS_PAGE) == seed + 7;
	PTEH = 0;
	count = EXCEPTIONS;
	add_result(value == 3 && read32(PROCESS_PAGE) == 0 && has_event(count, EVENT_MISS_READ, PROCESS_PAGE));

	//14: a page after C0000000
	write32(HIGH_PAGE + 0x100, seed + 9);
	add_result(read_memory(MEMORY + 0x12A100) == seed + 9 && read32(HIGH_PAGE + 0x100) == seed + 9);

	//15: without the privileged mode. The page has been used just before, but only the privileged mode can use it.
	for(i = 0; user_code + i < user_code_end; i++) {
		write16(USER_CODE_PAGE + i * 2, user_code[i]);
	}
	write32(USER_CODE_PAGE + 0x100, seed + 10);
	value = read32(BIG_PAGE + 0x4000) == seed * 3;
	count = EXCEPTIONS;
	value += run_user(USER_CODE_PAGE, USER_CODE_PAGE + 0x100) == seed + 10 && has_event(count, EVENT_TRAPA, LAST_ADDRESS);
	count = EXCEPTIONS;
	value += run_user(USER_CODE_PAGE, BIG_PAGE + 0x4000) == 0 && EXCEPTIONS == count + 2 && LAST_ADDRESS == BIG_PAGE + 0x4000;
	add_result(value == 3 && read32(BIG_PAGE + 0x4000) == seed * 3);

	//16: off and on again: the pages are still in the table
	if(new_table) {
		MMUCR &= ~TABLE_ON;
		MMUCR |= TABLE_ON;
	}
	write32(BIG_PAGE + 0x4004, seed + 11);
	add_result(read_memory(MEMORY + 0x4004) == seed + 11);

	//17: the target of the store queues changes 1000 times. Programs made with KallistiOS do this for each texture and each list.
	errors = 0;
	for(i = 0; i < 1000; i++) {
		static const u32 targets[] = { MEMORY + 0x140000, 0x04600000, MEMORY + 0x250000, 0x05300000 };
		errors += !send_queue(targets[i & 3] + (i & 0xFC) * 8, seed * 1000 + i);
	}
	RESULTS[3] += errors;
	add_result(errors == 0);

	//18: store queues without a target
	count = EXCEPTIONS;
	write32(0xE0300000, 1);
	add_result(has_event(count, EVENT_MISS_WRITE, 0xE0300000));

	//19: an empty table
	if(new_table) {
		MMUCR |= TABLE_CLEAR;
		count = EXCEPTIONS;
		add_result(read32(BIG_PAGE + 0x4000) == 0 && has_event(count, EVENT_MISS_READ, BIG_PAGE + 0x4000));
		MMUCR = 0;
	} else {
		add_result(1);
	}
}

int main(void)
{
	u32 frame = 0, all_good = 0xFFFFFFFF, i;
	init_picture();
	for(i = 0; i < 128; i++) {
		RESULTS[i] = 0;
	}
	__asm__ volatile("ldc %0, vbr" : : "r"(tlb_vectors));
	__asm__ volatile("ldc %0, sr" : : "r"(0x400000F0));
	for(;;) {
		//The tests take a part of the frame: they start at its beginning
		wait_interrupt(INT_VBLANK_OUT);
		run_tests(frame + 1, frame < FRAMES_WITH_NEW_TABLE);
		all_good &= good_tests;
		RESULTS[1] = test_count;
		RESULTS[2] = all_good;
		draw_results(test_count, all_good);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_CODE

//A very big program: 100000 small functions, all of them in each frame. RESULTS: [0] frames, [1] sum, [2] number of wrong sums
#define FUNCTIONS 0x8C400000
#define FUNCTION_COUNT 100000
#define FUNCTION_SIZE 32

int main(void)
{
	u32 frame = 0, i, sum;
	init_picture();
	RESULTS[2] = 0;
	for(i = 0; i < FUNCTION_COUNT; i++) {
		//mov.l @r5, r1; add r1, r4; add #i, r4; mov.l r4, @r5; rts; mov r4, r0
		static const u16 code[] = { 0x6152, 0x341C, 0x7400, 0x2542, 0x000B, 0x6043 };
		volatile u16* target = (volatile u16*)(FUNCTIONS | 0x20000000) + i * FUNCTION_SIZE / 2;
		u32 j;
		for(j = 0; j < sizeof(code) / 2; j++) {
			target[j] = code[j] | (j == 2 ? i & 0x7F : 0);
		}
	}
	for(;;) {
		u32 expected = 0, previous = 0;
		static volatile u32 value;
		wait_interrupt(INT_VBLANK_IN);
		value = 0;
		sum = 0;
		for(i = 0; i < FUNCTION_COUNT; i++) {
			sum = ((u32 (*)(u32, volatile u32*))(FUNCTIONS + i * FUNCTION_SIZE))(sum & 0xFFFF, &value);
			expected = (expected & 0xFFFF) + previous + (i & 0x7F);
			previous = expected;
		}
		RESULTS[1] = sum;
		RESULTS[2] += sum != expected;
		draw_results(1, RESULTS[2] == 0);
		RESULTS[0] = ++frame;
	}
}

#endif
