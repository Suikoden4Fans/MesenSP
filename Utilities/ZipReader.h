#pragma once
#include "pch.h"
#include "miniz.h"
#include "ArchiveReader.h"

class ZipReader : public ArchiveReader
{
private:
	mz_zip_archive _zipArchive;

protected:
	bool InternalLoadArchive(void* buffer, size_t size) override;
	vector<string> InternalGetFileList() override;

public:
	ZipReader();
	virtual ~ZipReader();

	bool ExtractFile(string filename, vector<uint8_t>& output) override;
	vector<ArchiveFileInfo> GetFileInfo() override;
	vector<vector<uint8_t>> ExtractFiles(const vector<uint32_t>& indexes) override;
};