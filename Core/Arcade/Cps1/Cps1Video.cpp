// license:BSD-3-Clause
// copyright-holders:Paul Leaman
//
//Ported from MAME (src/mame/capcom/cps1_v.cpp).
#include "pch.h"
#include "Arcade/Cps1/Cps1Video.h"
#include "Utilities/Serializer.h"

uint32_t Cps1Video::_spreadBits[256] = {};

Cps1Video::Cps1Video(const Cps1GameConfig& config, vector<uint8_t>& graphics, int32_t starsOffset) : _graphics(graphics)
{
	_config = &config;
	_chipB = &Cps1GameConfig::ChipsB[config.ChipB];
	_mapper = &Cps1GameConfig::GraphicsMappers[config.Mapper];

	for(uint32_t i = 0; i < 256; i++) {
		_spreadBits[i] = 0;
		for(int j = 0; j < 8; j++) {
			if(i & (1 << j)) {
				_spreadBits[i] |= 1 << (j * 4);
			}
		}
	}

	if(starsOffset >= 0) {
		_stars = vector<uint8_t>(graphics.begin() + starsOffset, graphics.begin() + starsOffset + StarCount * 8);
	}

	//One more word for the reads at the end of the memory
	_videoRam = new uint8_t[AddressableSize + 2];
	memset(_videoRam, 0, AddressableSize + 2);
	_paletteRam = new uint8_t[PaletteSize * 2];
	memset(_paletteRam, 0, PaletteSize * 2);

	_regsA[SpriteBase] = 0x9200;
	_regsA[Layer1Base] = 0x9000;
	_regsA[Layer2Base] = 0x9040;
	_regsA[Layer3Base] = 0x9080;
	_regsA[OtherBase] = 0x9100;
	_nextLine = FirstLine;
}

Cps1Video::~Cps1Video()
{
	delete[] _videoRam;
	delete[] _paletteRam;
}

uint32_t Cps1Video::GetBase(RegisterA reg, uint32_t size)
{
	//Some games don't write a multiple of the size (Captain Commando, Muscle Bomber): the chip ignores the lower bits
	return ((uint32_t)_regsA[reg] * 256) & ~(size - 1) & (AddressableSize - 1);
}

void Cps1Video::WriteRegisterA(uint32_t index, uint16_t value, uint16_t mask)
{
	_regsA[index] = (_regsA[index] & ~mask) | (value & mask);
	if(index == PaletteBase) {
		CopyPalette();
	}
}

//The CPS-B chip copies the palette to its own memory when the program writes its address
void Cps1Video::CopyPalette()
{
	uint16_t pages = _chipB->PaletteControl >= 0 ? _regsB[_chipB->PaletteControl / 2] : 0;
	uint32_t addr = GetBase(PaletteBase, 0x400);
	bool copied = false;
	for(int page = 0; page < 6; page++) {
		if(pages & (1 << page)) {
			for(uint32_t i = 0; i < 0x400; i++) {
				_paletteRam[page * 0x400 + i] = _videoRam[(addr + i) & (AddressableSize - 1)];
			}
			copied = true;
			addr += 0x400;
		} else if(copied) {
			//The first pages that aren't copied don't take space in the video RAM
			addr += 0x400;
		}
	}
}

//Returns the position of the tile in the ROM, or -1
int32_t Cps1Video::MapTile(Cps1GraphicsType type, uint32_t code)
{
	int shift = type == Cps1GraphicsType::Layer1 ? 0 : (type == Cps1GraphicsType::Layer3 ? 3 : 1);
	code <<= shift;

	const Cps1GraphicsRange* range = &Cps1GameConfig::GraphicsRanges[_mapper->FirstRange];
	for(int i = 0; i < _mapper->RangeCount; i++, range++) {
		if((range->Types & type) && code >= range->First && code <= range->Last) {
			uint32_t base = 0;
			for(int j = 0; j < range->Bank; j++) {
				base += _mapper->BankSizes[j];
			}
			return (base + (code & (_mapper->BankSizes[range->Bank] - 1))) >> shift;
		}
	}
	return -1;
}

//Some copies of the games have a different board, which ignores some registers
void Cps1Video::ApplyChanges()
{
	switch(_config->Changes & 0x0F) {
		case 0x01:
		case 0x02:
			_regsA[SpriteBase] = 0x9100;
			break;
	}

	if(_config->Changes == 0x88) {
		//3wondersb
		_regsB[0x30 / 2] = 0x3F;
		_regsA[VideoControl] = 0x3E;
		_regsA[Layer2Base] = 0x90C0;
		_regsA[Layer3Base] = 0x9100;
		_regsA[PaletteBase] = 0x9140;
	}
}

bool Cps1Video::IsLayerEnabled(int layer)
{
	uint16_t layerControl = _regsB[_chipB->LayerControl / 2];
	if(!(layerControl & _chipB->LayerMasks[layer])) {
		return false;
	}
	return (layer != 1 || (_regsA[VideoControl] & 0x04)) && (layer != 2 || (_regsA[VideoControl] & 0x08));
}

void Cps1Video::DrawLines(uint32_t line)
{
	line = std::min(line, FirstLine + Height);
	if(line <= _nextLine) {
		return;
	}

	uint32_t firstLine = _nextLine - FirstLine;
	uint32_t lastLine = line - FirstLine;
	_nextLine = line;

	ApplyChanges();
	if(_config->Changes & 0x80) {
		CopyPalette();
	}

	std::fill(_pixels + firstLine * Width, _pixels + lastLine * Width, BackgroundColor);
	std::fill(_priority + firstLine * Width, _priority + lastLine * Width, (uint8_t)0);

	DrawStars(firstLine, lastLine);

	//The program chooses the order of the layers (0 = sprites). Some colors of the layer just before the sprites can cover them.
	uint16_t layerControl = _regsB[_chipB->LayerControl / 2];
	for(int i = 0; i < 4; i++) {
		int layer = (layerControl >> (6 + i * 2)) & 0x03;
		if(layer == 0) {
			DrawSprites(firstLine, lastLine);
		} else if(IsLayerEnabled(layer - 1)) {
			bool updatePriority = i < 3 && ((layerControl >> (8 + i * 2)) & 0x03) == 0;
			DrawLayer(layer - 1, firstLine, lastLine, updatePriority);
		}
	}

	//Colors: 4 bits for the brightness, then red, green and blue
	for(uint32_t i = firstLine * Width; i < lastLine * Width; i++) {
		uint8_t* color = _paletteRam + _pixels[i] * 2;
		_frameBuffer[i] = (color[0] << 8) | color[1];
	}
}

void Cps1Video::EndFrame()
{
	DrawLines(FirstLine + Height);
	if(_regsA[VideoControl] & 0x8000) {
		//Upside down
		std::reverse(_frameBuffer, _frameBuffer + Width * Height);
	}

	ApplyChanges();
	uint32_t addr = GetBase(SpriteBase, SpriteRamSize);
	for(uint32_t i = 0; i < MaxSprites * 4; i++) {
		_sprites[i] = ReadWord(addr + i * 2);
	}

	_nextLine = FirstLine;
	_frameCount++;
}

__forceinline void Cps1Video::DrawTilePixels(uint16_t* output, uint8_t* priority, int32_t x, uint32_t pixels, uint16_t palette, uint16_t coveringPens, bool updatePriority)
{
	for(int i = 0; i < 8; i++, x++, pixels <<= 4) {
		if((uint32_t)x < Width) {
			uint8_t pen = pixels >> 28;
			if(pen != TransparentPen) {
				output[x] = palette | pen;
			}
			if(updatePriority && (coveringPens & (1 << pen))) {
				priority[x] |= TileOverSprites;
			}
		}
	}
}

void Cps1Video::DrawLayer(int layer, uint32_t firstLine, uint32_t lastLine, bool updatePriority)
{
	static constexpr Cps1GraphicsType types[3] = { Cps1GraphicsType::Layer1, Cps1GraphicsType::Layer2, Cps1GraphicsType::Layer3 };

	//Position of the layers on some of the copies
	static constexpr int16_t offsets[16][3] = {
		{},
		{ -0x0C, -0x0E, -0x10 },
		{ -0x10, -0x10, -0x10 },
		{ -0x08, -0x0B, -0x0C },
		{},
		{},
		{},
		{},
		{ 0x04, 0x06, 0x0A },
		{},
		{},
		{},
		{},
		{},
		{ -0x46, -0x40, -0x46 },
		{ -0x40, -0x40, -0x40 }
	};

	//Layers of 64x64 tiles: 8x8, 16x16 or 32x32 pixels
	int tileShift = 3 + layer;
	uint32_t tileSize = 1 << tileShift;
	uint32_t sizeMask = (64 << tileShift) - 1;

	uint32_t base = GetBase((RegisterA)(Layer1Base + layer), 0x4000);
	uint32_t scrollX = (uint32_t)(_regsA[Layer1ScrollX + layer * 2] + offsets[_config->Changes & 0x0F][layer]);
	uint32_t scrollY = _regsA[Layer1ScrollY + layer * 2];
	bool lineScroll = layer == 1 && (_regsA[VideoControl] & 0x01);
	uint32_t lineScrollBase = GetBase(OtherBase, 0x800);

	uint16_t coveringPens[4] = {};
	for(int i = 0; i < 4; i++) {
		coveringPens[i] = _chipB->Priorities[i] >= 0 ? _regsB[_chipB->Priorities[i] / 2] : 0;
	}

	uint32_t graphicsSize = (uint32_t)_graphics.size();
	for(uint32_t line = firstLine; line < lastLine; line++) {
		uint32_t y = (line + FirstLine + scrollY) & sizeMask;
		uint32_t row = y >> tileShift;
		uint32_t tileRow = y & (tileSize - 1);

		uint32_t lineScrollX = scrollX;
		if(lineScroll) {
			lineScrollX += ReadWord(lineScrollBase + ((line + FirstLine + _regsA[LineScrollOffset]) & 0x3FF) * 2);
		}

		uint32_t x = (FirstColumn + lineScrollX) & sizeMask;
		uint32_t column = x >> tileShift;
		uint16_t* output = _pixels + line * Width;
		uint8_t* priority = _priority + line * Width;
		for(int32_t pos = -(int32_t)(x & (tileSize - 1)); pos < (int32_t)Width; pos += tileSize, column = (column + 1) & 0x3F) {
			//The tiles are stored in columns of 256 lines
			uint32_t index = 0;
			switch(layer) {
				case 0: index = (row & 0x1F) + (column << 5) + ((row & 0x20) << 6); break;
				case 1: index = (row & 0x0F) + (column << 4) + ((row & 0x30) << 6); break;
				case 2: index = (row & 0x07) + (column << 3) + ((row & 0x38) << 6); break;
			}

			uint16_t code = ReadWord(base + index * 4);
			uint16_t attributes = ReadWord(base + index * 4 + 2);
			if(layer == 2) {
				code &= 0x3FFF;
			}

			uint16_t pens = coveringPens[(attributes >> 7) & 0x03];
			int32_t tile = MapTile(types[layer], code);
			if(tile < 0) {
				//Not in the ROMs: transparent
				if(updatePriority && (pens & (1 << TransparentPen))) {
					for(int32_t i = std::max(pos, 0), end = std::min(pos + (int32_t)tileSize, (int32_t)Width); i < end; i++) {
						priority[i] |= TileOverSprites;
					}
				}
				continue;
			}

			uint16_t palette = (((attributes & 0x1F) + 0x20 * (layer + 1)) << 4);
			bool flipX = attributes & 0x20;
			uint32_t tileLine = (attributes & 0x40) ? (tileSize - 1 - tileRow) : tileRow;

			//Graphics: 64 bytes (8x8, only half of them are used: 2 columns of tiles share them), 128 bytes or 512 bytes for each tile
			uint32_t addr;
			switch(layer) {
				case 0: addr = tile * 64 + tileLine * 8 + ((index & 0x20) ? 4 : 0); break;
				case 1: addr = tile * 128 + tileLine * 8; break;
				default: addr = tile * 512 + tileLine * 16; break;
			}
			addr %= graphicsSize;

			int blockCount = 1 << layer;
			for(int i = 0; i < blockCount; i++) {
				uint32_t pixels = flipX ? FlipPixels(ReadPixels(addr + (blockCount - 1 - i) * 4)) : ReadPixels(addr + i * 4);
				DrawTilePixels(output, priority, pos + i * 8, pixels, palette, pens, updatePriority);
			}
		}
	}
}

//Background of Forgotten Worlds and Strider: two layers of stars that blink
void Cps1Video::DrawStars(uint32_t firstLine, uint32_t lastLine)
{
	if(_stars.empty()) {
		return;
	}

	uint32_t offset = (_regsA[VideoControl] & 0x8000) ? 1 : 0;
	for(int layer = 0; layer < 2; layer++) {
		if(!IsLayerEnabled(3 + layer)) {
			continue;
		}

		//The first layer uses the second registers
		uint32_t scrollX = _regsA[layer == 0 ? Stars2ScrollX : Stars1ScrollX];
		uint32_t scrollY = _regsA[layer == 0 ? Stars2ScrollY : Stars1ScrollY];
		for(uint32_t i = 0; i < StarCount; i++) {
			uint8_t star = _stars[i * 8 + (layer == 0 ? 4 : 0)];
			if((star & 0x1F) == 0x0F) {
				continue;
			}

			//(Upside down, the stars are one pixel away from the rest of the picture, like in MAME)
			uint32_t x = (((i / 256) * 32 - scrollX + (star & 0x1F)) & 0x1FF) - FirstColumn - offset;
			uint32_t y = (((i % 256) - scrollY) & 0xFF) - FirstLine - offset;
			if(x < Width && y >= firstLine && y < lastLine) {
				uint32_t blink = (_frameCount / 16) % ((star & 0x80) ? 15 : 16);
				_pixels[y * Width + x] = (layer == 0 ? 0xA00 : 0x800) + ((star & 0xE0) >> 1) + blink;
			}
		}
	}
}

void Cps1Video::DrawSprite(uint32_t code, uint16_t palette, bool flipX, bool flipY, int32_t x, int32_t y, uint32_t firstLine, uint32_t lastLine)
{
	x -= FirstColumn;
	y -= FirstLine;
	if(x <= -16 || x >= (int32_t)Width || y + 16 <= (int32_t)firstLine || y >= (int32_t)lastLine) {
		return;
	}

	uint32_t addr = (uint32_t)(((uint64_t)code * 128) % _graphics.size());
	for(int32_t row = 0; row < 16; row++) {
		int32_t line = y + row;
		if(line < (int32_t)firstLine || line >= (int32_t)lastLine) {
			continue;
		}

		uint32_t rowAddr = addr + (flipY ? 15 - row : row) * 8;
		uint16_t* output = _pixels + line * Width;
		uint8_t* priority = _priority + line * Width;
		for(int half = 0; half < 2; half++) {
			uint32_t pixels = flipX ? FlipPixels(ReadPixels(rowAddr + (1 - half) * 4)) : ReadPixels(rowAddr + half * 4);
			if(pixels == 0xFFFFFFFF) {
				continue;
			}
			for(int32_t i = x + half * 8, end = i + 8; i < end; i++, pixels <<= 4) {
				uint8_t pen = pixels >> 28;
				if(pen != TransparentPen && (uint32_t)i < Width) {
					//A sprite also hides the next ones where a layer covers it
					if(priority[i] == 0) {
						output[i] = palette | pen;
					}
					priority[i] |= SpriteDrawn;
				}
			}
		}
	}
}

void Cps1Video::DrawSprites(uint32_t firstLine, uint32_t lastLine)
{
	//Find the last sprite
	int32_t count = 0;
	while(count < (int32_t)MaxSprites) {
		if((_config->Changes & 0x0F) == 3 ? _sprites[count * 4 + 1] >= 0x8000 : (_sprites[count * 4 + 3] & 0xFF00) == 0xFF00) {
			break;
		}
		count++;
	}

	//The first sprite is over the other ones (but not on all the copies)
	bool reverseOrder = _config->Changes & 0x40;
	for(int32_t i = 0; i < count; i++) {
		uint16_t* sprite = _sprites + (reverseOrder ? count - 1 - i : i) * 4;
		uint16_t attributes = sprite[3];
		int32_t code = MapTile(Cps1GraphicsType::Sprites, sprite[2]);
		if(code < 0) {
			continue;
		}

		uint16_t palette = (attributes & 0x1F) << 4;
		bool flipX = attributes & 0x20;
		bool flipY = attributes & 0x40;
		int32_t columns = ((attributes >> 8) & 0x0F) + 1;
		int32_t rows = (attributes >> 12) + 1;
		for(int32_t row = 0; row < rows; row++) {
			int32_t y = (sprite[1] + row * 16) & 0x1FF;
			int32_t tileRow = flipY ? rows - 1 - row : row;
			for(int32_t column = 0; column < columns; column++) {
				int32_t x = (sprite[0] + column * 16) & 0x1FF;
				int32_t tileColumn = flipX ? columns - 1 - column : column;
				DrawSprite((code & ~0x0F) + ((code + tileColumn) & 0x0F) + 0x10 * tileRow, palette, flipX, flipY, x, y, firstLine, lastLine);
			}
		}
	}
}

void Cps1Video::Serialize(Serializer& s)
{
	SVArray(_videoRam, VideoRamSize);
	SVArray(_paletteRam, PaletteSize * 2);
	SVArray(_regsA, 0x20);
	SVArray(_regsB, 0x20);
	SVArray(_sprites, MaxSprites * 4);
	SV(_frameCount);
	SV(_nextLine);
}
