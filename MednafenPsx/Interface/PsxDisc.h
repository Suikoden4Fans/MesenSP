#pragma once
#include <mednafen/mednafen.h>
#include <mednafen/cdrom/CDInterface.h>
#include "PsxCore.h"

struct DiscImage;

//A disc, for Mednafen's code. The images are read by Beetle Saturn's code (BeetleSaturn/Interface/DiscImage.h).
class PsxDisc final : public Mednafen::CDInterface
{
private:
	DiscImage* _disc = nullptr;
	std::string _path;

	bool ReadFile(const std::string& name, uint8_t* out, uint32_t size);

public:
	//Returns null when the file can't be opened. The path is in UTF-8.
	static std::unique_ptr<PsxDisc> Open(const std::string& path);
	~PsxDisc() override;

	const std::string& GetPath() { return _path; }

	//Returns false when it isn't a PlayStation disc
	bool Identify(PsxDiscInfo& info);

	void HintReadSector(int32 lba) override;
	bool ReadRawSector(uint8* buf, int32 lba) override;
	bool ReadRawSectorPWOnly(uint8* pwbuf, int32 lba, bool hint_fullread) override;
};
