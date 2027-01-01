// license:BSD-3-Clause
// copyright-holders:Paul Leaman
//
//Ported from MAME (src/mame/capcom/cps1_v.cpp).
#pragma once
#include "pch.h"
#include "Arcade/Cps1/Cps1GameConfig.h"
#include "Utilities/ISerializable.h"

//The picture of the CPS1 boards: the CPS-A chip reads the graphics' RAM, and the CPS-B chip mixes the sprites and the 3 layers.
//A picture is made when all its lines were shown, with the state that the chips have at this time, like MAME does.
class Cps1Video final : public ISerializable
{
public:
	static constexpr uint32_t Width = 384;
	static constexpr uint32_t Height = 224;
	static constexpr uint32_t FirstColumn = 64;
	static constexpr uint32_t FirstLine = 16;

	static constexpr uint32_t VideoRamSize = 0x30000;
	static constexpr uint32_t PaletteSize = 0xC00;

	enum RegisterA
	{
		SpriteBase = 0x00 / 2,
		Layer1Base = 0x02 / 2,
		Layer2Base = 0x04 / 2,
		Layer3Base = 0x06 / 2,
		OtherBase = 0x08 / 2, //Scrolling of each line
		PaletteBase = 0x0A / 2,
		Layer1ScrollX = 0x0C / 2,
		Layer1ScrollY = 0x0E / 2,
		Layer2ScrollX = 0x10 / 2,
		Layer2ScrollY = 0x12 / 2,
		Layer3ScrollX = 0x14 / 2,
		Layer3ScrollY = 0x16 / 2,
		Stars1ScrollX = 0x18 / 2,
		Stars1ScrollY = 0x1A / 2,
		Stars2ScrollX = 0x1C / 2,
		Stars2ScrollY = 0x1E / 2,
		LineScrollOffset = 0x20 / 2,
		VideoControl = 0x22 / 2
	};

private:
	//The chips can address 256 KB, but the boards have 192 KB
	static constexpr uint32_t AddressableSize = 0x40000;
	static constexpr uint32_t SpriteRamSize = 0x800;
	static constexpr uint32_t MaxSprites = SpriteRamSize / 8;
	static constexpr uint16_t BackgroundColor = 0xBFF;
	static constexpr uint32_t StarCount = 0x1000;
	static constexpr uint8_t TransparentPen = 15;

	//Values of _priority
	static constexpr uint8_t TileOverSprites = 1;
	static constexpr uint8_t SpriteDrawn = 2;

	const Cps1GameConfig* _config = nullptr;
	const Cps1ChipB* _chipB = nullptr;
	const Cps1GraphicsMapper* _mapper = nullptr;

	vector<uint8_t>& _graphics;
	vector<uint8_t> _stars;

	uint8_t* _videoRam = nullptr;
	uint8_t* _paletteRam = nullptr;

	uint16_t _regsA[0x20] = {};
	uint16_t _regsB[0x20] = {};
	uint16_t _sprites[MaxSprites * 4] = {}; //The sprites are shown one picture after the program wrote them

	uint32_t _frameCount = 0;
	uint32_t _nextLine = 0; //First line that isn't drawn yet

	//Spreads the 8 bits of a byte over 8 pixels (4 bits each, the first pixel in the upper bits)
	static uint32_t _spreadBits[256];

	uint16_t _pixels[Width * Height] = {};
	uint8_t _priority[Width * Height] = {};
	uint16_t _frameBuffer[Width * Height] = {};

	__forceinline uint16_t ReadWord(uint32_t addr)
	{
		addr &= AddressableSize - 1;
		return (_videoRam[addr] << 8) | _videoRam[addr + 1];
	}

	uint32_t GetBase(RegisterA reg, uint32_t size);
	int32_t MapTile(Cps1GraphicsType type, uint32_t code);

	//Returns 8 pixels, with the left one in the upper bits
	__forceinline uint32_t ReadPixels(uint32_t addr)
	{
		uint8_t* data = _graphics.data() + addr;
		return _spreadBits[data[0]] | (_spreadBits[data[1]] << 1) | (_spreadBits[data[2]] << 2) | (_spreadBits[data[3]] << 3);
	}

	static __forceinline uint32_t FlipPixels(uint32_t value)
	{
		value = ((value & 0x0F0F0F0F) << 4) | ((value >> 4) & 0x0F0F0F0F);
		value = ((value & 0x00FF00FF) << 8) | ((value >> 8) & 0x00FF00FF);
		return (value << 16) | (value >> 16);
	}

	void ApplyChanges();
	bool IsLayerEnabled(int layer);
	void DrawStars(uint32_t firstLine, uint32_t lastLine);
	void DrawLayer(int layer, uint32_t firstLine, uint32_t lastLine, bool updatePriority);
	void DrawTilePixels(uint16_t* output, uint8_t* priority, int32_t x, uint32_t pixels, uint16_t palette, uint16_t coveringPens, bool updatePriority);
	void DrawSprites(uint32_t firstLine, uint32_t lastLine);
	void DrawSprite(uint32_t code, uint16_t palette, bool flipX, bool flipY, int32_t x, int32_t y, uint32_t firstLine, uint32_t lastLine);
	void CopyPalette();

public:
	Cps1Video(const Cps1GameConfig& config, vector<uint8_t>& graphics, int32_t starsOffset);
	~Cps1Video();

	uint8_t* GetVideoRam() { return _videoRam; }
	uint8_t* GetPaletteRam() { return _paletteRam; }
	uint16_t* GetFrameBuffer() { return _frameBuffer; }
	uint32_t GetFrameCount() { return _frameCount; }
	uint16_t* GetRegistersA() { return _regsA; }
	uint16_t* GetRegistersB() { return _regsB; }

	void WriteRegisterA(uint32_t index, uint16_t value, uint16_t mask);

	//Draws the lines above this one (16 - 240) that aren't drawn yet
	void DrawLines(uint32_t line);

	//Called after the last line
	void EndFrame();

	void Serialize(Serializer& s) override;
};
