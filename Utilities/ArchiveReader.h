#pragma once
#include "pch.h"

struct ArchiveFileInfo
{
	string Name;
	uint64_t Size;
	uint32_t Crc;
	uint32_t Index; //Position in the archive
};

class ArchiveReader
{
protected:
	bool _initialized = false;
	uint8_t* _buffer = nullptr;
	virtual bool InternalLoadArchive(void* buffer, size_t size) = 0;
	virtual vector<string> InternalGetFileList() = 0;

public:
	virtual ~ArchiveReader();

	bool LoadArchive(void* buffer, size_t size);
	bool LoadArchive(vector<uint8_t>& data);
	bool LoadArchive(string filename);
	bool LoadArchive(std::istream& in);

	bool GetStream(string filename, std::stringstream& stream);

	vector<string> GetFileList(std::initializer_list<string> extensions = {});
	vector<string> GetRomFileList();
	bool CheckFile(string filename);

	virtual bool ExtractFile(string filename, vector<uint8_t>& output) = 0;

	//All the files of the archive, with their checksums
	virtual vector<ArchiveFileInfo> GetFileInfo() = 0;

	//Extracts several files (see ArchiveFileInfo::Index). Files that can't be extracted are empty.
	virtual vector<vector<uint8_t>> ExtractFiles(const vector<uint32_t>& indexes) = 0;

	static unique_ptr<ArchiveReader> GetReader(std::istream& in);
	static unique_ptr<ArchiveReader> GetReader(string filepath);
};