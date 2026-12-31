#include "PsxDisc.h"
#include <cctype>
#include "../../BeetleSaturn/Interface/DiscImage.h"

using namespace Mednafen;

static constexpr int SectorSize = 2048;

//---- Mednafen's functions for discs that the engine uses ----

namespace Mednafen
{
	CDInterface::CDInterface() : UnrecoverableError(false)
	{
	}
	CDInterface::~CDInterface()
	{
	}
	bool CDInterface::NonDeterministic_CheckSectorReady(int32)
	{ return true; }
	Stream* CDInterface::MakeStream(int32, uint32)
	{ return nullptr; }

	uint8 CDInterface::ReadSectors(uint8* buf, int32 lba, uint32 sector_count)
	{
		uint8 firstMode = 0;
		for(uint32 i = 0; i < sector_count; i++) {
			uint8 sector[2352 + 96];
			if(!ReadRawSector(sector, lba + i)) {
				return 0;
			}
			const uint8 mode = sector[15];
			const bool isForm2 = mode == 2 && (sector[18] & 0x20);
			if((mode != 1 && mode != 2) || isForm2 || !CDUtility::edc_lec_check_and_correct(sector, mode == 2)) {
				return 0;
			}
			memcpy(buf + i * SectorSize, sector + (mode == 2 ? 24 : 16), SectorSize);
			firstMode = firstMode ? firstMode : mode;
		}
		return firstMode;
	}

	namespace CDUtility
	{
		bool edc_lec_check_and_correct(uint8* sector_data, bool xa)
		{ return DiscImage_CorrectSector(sector_data, xa); }
		void subq_deinterleave(const uint8* subpw_buf, uint8* subq_buf)
		{ DiscImage_GetSubchannelQ(subpw_buf, subq_buf); }
	}

	uint16 crc16_ccitt(const uint16 initial, const void* data, const size_t len)
	{
		uint16 crc = initial;
		for(size_t i = 0; i < len; i++) {
			crc ^= ((const uint8*)data)[i] << 8;
			for(int bit = 0; bit < 8; bit++) {
				crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
			}
		}
		return crc;
	}
}

//---- The disc ----

std::unique_ptr<PsxDisc> PsxDisc::Open(const std::string& path)
{
	DiscImage* image = DiscImage_Open(path.c_str());
	if(!image) {
		return nullptr;
	}

	std::unique_ptr<PsxDisc> disc(new PsxDisc());
	disc->_disc = image;
	disc->_path = path;

	DiscImageToc toc;
	DiscImage_ReadToc(image, &toc);
	disc->disc_toc.first_track = toc.FirstTrack;
	disc->disc_toc.last_track = toc.LastTrack;
	disc->disc_toc.disc_type = toc.DiscType;
	for(int i = 0; i <= 100; i++) {
		disc->disc_toc.tracks[i].adr = toc.Tracks[i].Adr;
		disc->disc_toc.tracks[i].control = toc.Tracks[i].Control;
		disc->disc_toc.tracks[i].lba = toc.Tracks[i].Lba;
		disc->disc_toc.tracks[i].valid = toc.Tracks[i].IsValid;
	}
	return disc;
}

PsxDisc::~PsxDisc()
{
	if(_disc) {
		DiscImage_Close(_disc);
	}
}

void PsxDisc::HintReadSector(int32 lba)
{
	DiscImage_Prepare(_disc, lba);
}

bool PsxDisc::ReadRawSector(uint8* buf, int32 lba)
{
	return DiscImage_ReadSector(_disc, buf, lba);
}

bool PsxDisc::ReadRawSectorPWOnly(uint8* pwbuf, int32 lba, bool hint_fullread)
{
	return DiscImage_ReadSubchannels(_disc, pwbuf, lba, hint_fullread);
}

//The start of a file that is in the disc's main folder
bool PsxDisc::ReadFile(const std::string& name, uint8_t* out, uint32_t size)
{
	uint8_t sector[SectorSize];
	if(!ReadSectors(sector, 16, 1) || memcmp(sector, "\x01"
																	 "CD001",
													 6) != 0) {
		return false;
	}

	const uint32_t folder = MDFN_de32lsb(sector + 0x9E);
	const uint32_t folderSize = std::min<uint32_t>(MDFN_de32lsb(sector + 0xA6), 256 * SectorSize);
	for(uint32_t i = 0; i < folderSize / SectorSize; i++) {
		if(!ReadSectors(sector, folder + i, 1)) {
			return false;
		}
		for(int offset = 0; offset < SectorSize - 33 && sector[offset] >= 33 && offset + sector[offset] <= SectorSize; offset += sector[offset]) {
			const uint8_t* entry = sector + offset;
			if(33 + entry[32] <= entry[0] && name == std::string((const char*)entry + 33, entry[32])) {
				const uint32_t start = MDFN_de32lsb(entry + 2);
				const uint32_t fileSize = MDFN_de32lsb(entry + 10);
				memset(out, 0, size);
				for(uint32_t position = 0; position < std::min(size, fileSize); position += SectorSize) {
					uint8_t data[SectorSize];
					if(!ReadSectors(data, start + position / SectorSize, 1)) {
						return false;
					}
					memcpy(out + position, data, std::min({ (uint32_t)SectorSize, size - position, fileSize - position }));
				}
				return true;
			}
		}
	}
	return false;
}

static std::string ToUpper(std::string text)
{
	for(char& c : text) {
		c = (char)toupper((unsigned char)c);
	}
	return text;
}

//SYSTEM.CNF: "BOOT = cdrom:\SLUS_005.94;1"
static std::string GetProgramName(const std::string& systemFile)
{
	size_t start = ToUpper(systemFile).find("BOOT");
	size_t equal = start == std::string::npos ? start : systemFile.find('=', start);
	if(equal == std::string::npos) {
		return "";
	}
	std::string name = systemFile.substr(equal + 1, systemFile.find_first_of("\r\n", equal) - equal - 1);
	name = name.substr(0, name.find(';'));
	size_t folder = name.find_last_of("\\/:");
	name = folder == std::string::npos ? name : name.substr(folder + 1);
	while(!name.empty() && (unsigned char)name[0] <= ' ') {
		name = name.substr(1);
	}
	return ToUpper(name.substr(0, name.find_first_of(" \t")));
}

bool PsxDisc::Identify(PsxDiscInfo& info)
{
	info = {};

	uint8_t license[SectorSize] = {};
	const uint8_t mode = ReadSectors(license, 4, 1);
	std::string text;
	for(int i = 0; i < 0x60; i++) {
		if(license[i] > ' ' && license[i] < 0x80) {
			text.push_back((char)tolower(license[i]));
		}
	}
	bool isPsxDisc = mode == 2 && text.find("licensedby") != std::string::npos;
	if(text.find("america") != std::string::npos) {
		info.Region = PsxRegion::NorthAmerica;
	} else if(text.find("europe") != std::string::npos) {
		info.Region = PsxRegion::Europe;
	} else if(isPsxDisc) {
		info.Region = PsxRegion::Japan;
	}

	uint8_t header[SectorSize];
	if(ReadSectors(header, 16, 1) && memcmp(header, "\x01"
																	"CD001",
													6) == 0) {
		isPsxDisc |= memcmp(header + 8, "PLAYSTATION", 11) == 0;
		info.Title = std::string((const char*)header + 40, 32);
		info.Title = info.Title.substr(0, info.Title.find('\0'));
		while(!info.Title.empty() && info.Title.back() == ' ') {
			info.Title.pop_back();
		}
	}

	std::string name;
	uint8_t systemFile[SectorSize + 1] = {};
	if(ReadFile("SYSTEM.CNF;1", systemFile, SectorSize)) {
		name = GetProgramName((const char*)systemFile);
		//4 letters and 5 digits: SLUS_005.94
		std::string letters;
		std::string digits;
		for(char c : name) {
			if(isalpha((unsigned char)c) && digits.empty()) {
				letters.push_back(c);
			} else if(isdigit((unsigned char)c)) {
				digits.push_back(c);
			}
		}
		if(letters.size() == 4 && digits.size() == 5) {
			isPsxDisc = true;
			info.ProductId = letters + "-" + digits;
			if(letters[0] == 'S') {
				//SLUS, SCES, SLPM, SLKA...
				switch(letters[2]) {
					case 'U': info.Region = PsxRegion::NorthAmerica; break;
					case 'E': info.Region = PsxRegion::Europe; break;
					case 'P':
					case 'B':
					case 'K':
					case 'A': info.Region = PsxRegion::Japan; break;
				}
			}
		}
	}

	uint8_t programHeader[0x80];
	if(ReadFile((name.empty() ? "PSX.EXE" : name) + ";1", programHeader, sizeof(programHeader)) && memcmp(programHeader, "PS-X EXE", 8) == 0) {
		info.EntryPoint = MDFN_de32lsb(programHeader + 0x10);
	}
	return isPsxDisc;
}
