#pragma once

/* Beetle Saturn's reader of disc images (.cue, .ccd, .chd, .toc), for the other engines: MednafenPsx uses it. */

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct DiscImage DiscImage;

	typedef struct DiscImageTrack
	{
		uint8_t Adr;
		uint8_t Control;
		uint32_t Lba;
		bool IsValid;
	} DiscImageTrack;

	typedef struct DiscImageToc
	{
		uint8_t FirstTrack;
		uint8_t LastTrack;
		uint8_t DiscType;
		DiscImageTrack Tracks[100 + 1]; /* 0: not used, 100: end of the disc */
	} DiscImageToc;

	/* Returns null when the file can't be opened. The path is in UTF-8. */
	DiscImage* DiscImage_Open(const char* path);
	void DiscImage_Close(DiscImage* disc);
	void DiscImage_ReadToc(DiscImage* disc, DiscImageToc* toc);

	/* The sector will be read soon */
	void DiscImage_Prepare(DiscImage* disc, int32_t lba);
	/* 2352 bytes, and 96 bytes of the subchannels P to W */
	bool DiscImage_ReadSector(DiscImage* disc, uint8_t* out, int32_t lba);
	/* Only the 96 bytes of the subchannels */
	bool DiscImage_ReadSubchannels(DiscImage* disc, uint8_t* out, int32_t lba, bool prepare);

	/* 12 bytes of the subchannel Q, from the 96 bytes of the subchannels */
	void DiscImage_GetSubchannelQ(const uint8_t* subchannels, uint8_t* out);
	/* Returns false when the sector has errors that can't be corrected */
	bool DiscImage_CorrectSector(uint8_t* sector, bool isMode2);

#ifdef __cplusplus
}
#endif
