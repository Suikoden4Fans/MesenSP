#pragma once
#include "pch.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/Video/BaseVideoFilter.h"

//Converts the board's colors (4 bits for the brightness, red, green and blue) to ARGB
class ArcadeDefaultVideoFilter : public BaseVideoFilter
{
private:
	uint32_t _palette[0x10000] = {};
	VideoConfig _videoConfig = {};

	void InitLookupTable()
	{
		VideoConfig& config = _emu->GetSettings()->GetVideoConfig();
		InitConversionMatrix(config.Hue, config.Saturation);

		for(uint32_t i = 0; i < 0x10000; i++) {
			uint32_t color = GetColor((uint16_t)i);
			uint8_t r = (uint8_t)(color >> 16);
			uint8_t g = (uint8_t)(color >> 8);
			uint8_t b = (uint8_t)color;
			if(config.Hue != 0 || config.Saturation != 0 || config.Brightness != 0 || config.Contrast != 0) {
				ApplyColorOptions(r, g, b, config.Brightness, config.Contrast);
			}
			_palette[i] = 0xFF000000 | (r << 16) | (g << 8) | b;
		}
		_videoConfig = config;
	}

protected:
	void OnBeforeApplyFilter() override
	{
		VideoConfig& config = _emu->GetSettings()->GetVideoConfig();
		if(_videoConfig.Hue != config.Hue || _videoConfig.Saturation != config.Saturation || _videoConfig.Contrast != config.Contrast || _videoConfig.Brightness != config.Brightness) {
			InitLookupTable();
		}
		_blendFilter.SetEnabled(_emu->GetSettings()->GetArcadeConfig().BlendFrames);
	}

public:
	ArcadeDefaultVideoFilter(Emulator* emu) : BaseVideoFilter(emu)
	{
		InitLookupTable();
	}

	static uint32_t GetColor(uint16_t color)
	{
		//Without the brightness, a color still has a third of its value (the resistors of the board)
		uint32_t brightness = 0x0F + ((color >> 12) << 1);
		uint32_t r = ((color >> 8) & 0x0F) * 0x11 * brightness / 0x2D;
		uint32_t g = ((color >> 4) & 0x0F) * 0x11 * brightness / 0x2D;
		uint32_t b = (color & 0x0F) * 0x11 * brightness / 0x2D;
		return 0xFF000000 | (r << 16) | (g << 8) | b;
	}

	void ApplyFilter(uint16_t* ppuOutputBuffer) override
	{
		uint32_t* out = GetOutputBuffer();
		for(uint32_t i = 0, len = _baseFrameInfo.Height * _baseFrameInfo.Width; i < len; i++) {
			out[i] = _palette[ppuOutputBuffer[i]];
		}
	}
};
