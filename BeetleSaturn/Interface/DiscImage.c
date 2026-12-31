#include "mednafen/mednafen-types.h"
#include "mednafen/cdrom/CDUtility.h"
#include "mednafen/cdrom/cdromif.h"

#include "DiscImage.h"

DiscImage* DiscImage_Open(const char* path)
{
	CDUtility_Init();
	return (DiscImage*)CDIF_Open(path, false);
}

void DiscImage_Close(DiscImage* disc)
{
	CDIF_Close((CDIF*)disc);
}

void DiscImage_ReadToc(DiscImage* disc, DiscImageToc* out)
{
	int i;
	TOC toc;
	CDIF_ReadTOC((CDIF*)disc, &toc);
	out->FirstTrack = toc.first_track;
	out->LastTrack = toc.last_track;
	out->DiscType = toc.disc_type;
	for(i = 0; i <= 100; i++) {
		out->Tracks[i].Adr = toc.tracks[i].adr;
		out->Tracks[i].Control = toc.tracks[i].control;
		out->Tracks[i].Lba = toc.tracks[i].lba;
		out->Tracks[i].IsValid = toc.tracks[i].valid;
	}
}

void DiscImage_Prepare(DiscImage* disc, int32_t lba)
{
	CDIF_HintReadSector((CDIF*)disc, lba);
}

bool DiscImage_ReadSector(DiscImage* disc, uint8_t* out, int32_t lba)
{
	return CDIF_ReadRawSector((CDIF*)disc, out, lba);
}

bool DiscImage_ReadSubchannels(DiscImage* disc, uint8_t* out, int32_t lba, bool prepare)
{
	return CDIF_ReadRawSectorPWOnly((CDIF*)disc, out, lba, prepare);
}

void DiscImage_GetSubchannelQ(const uint8_t* subchannels, uint8_t* out)
{
	subq_deinterleave(subchannels, out);
}

bool DiscImage_CorrectSector(uint8_t* sector, bool isMode2)
{
	return edc_lec_check_and_correct(sector, isMode2);
}
