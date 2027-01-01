#include "pch.h"
#include <string.h>
#include <sstream>
#include "ZipReader.h"

ZipReader::ZipReader()
{
	memset(&_zipArchive, 0, sizeof(mz_zip_archive));
}

ZipReader::~ZipReader()
{
	if(_initialized) {
		mz_zip_reader_end(&_zipArchive);
	}
}

bool ZipReader::InternalLoadArchive(void* buffer, size_t size)
{
	if(_initialized) {
		mz_zip_reader_end(&_zipArchive);
		memset(&_zipArchive, 0, sizeof(mz_zip_archive));
		_initialized = false;
	}

	return mz_zip_reader_init_mem(&_zipArchive, buffer, size, 0) != 0;
}

vector<string> ZipReader::InternalGetFileList()
{
	vector<string> fileList;
	if(_initialized) {
		for(int i = 0, len = (int)mz_zip_reader_get_num_files(&_zipArchive); i < len; i++) {
			mz_zip_archive_file_stat file_stat;
			if(!mz_zip_reader_file_stat(&_zipArchive, i, &file_stat)) {
				std::cout << "mz_zip_reader_file_stat() failed!" << std::endl;
			}

			fileList.push_back(file_stat.m_filename);
		}
	}
	return fileList;
}

bool ZipReader::ExtractFile(string filename, vector<uint8_t>& output)
{
	if(_initialized) {
		size_t uncompSize;
		void* p = mz_zip_reader_extract_file_to_heap(&_zipArchive, filename.c_str(), &uncompSize, 0);
		if(!p) {
			return false;
		}

		output = vector<uint8_t>((uint8_t*)p, (uint8_t*)p + uncompSize);

		mz_free(p);

		return true;
	}

	return false;
}

vector<ArchiveFileInfo> ZipReader::GetFileInfo()
{
	vector<ArchiveFileInfo> files;
	if(_initialized) {
		for(uint32_t i = 0, len = mz_zip_reader_get_num_files(&_zipArchive); i < len; i++) {
			mz_zip_archive_file_stat fileStat;
			if(!mz_zip_reader_is_file_a_directory(&_zipArchive, i) && mz_zip_reader_file_stat(&_zipArchive, i, &fileStat)) {
				files.push_back({ fileStat.m_filename, fileStat.m_uncomp_size, (uint32_t)fileStat.m_crc32, i });
			}
		}
	}
	return files;
}

vector<vector<uint8_t>> ZipReader::ExtractFiles(const vector<uint32_t>& indexes)
{
	vector<vector<uint8_t>> output(indexes.size());
	for(size_t i = 0; _initialized && i < indexes.size(); i++) {
		size_t size = 0;
		void* data = mz_zip_reader_extract_to_heap(&_zipArchive, indexes[i], &size, 0);
		if(data) {
			output[i] = vector<uint8_t>((uint8_t*)data, (uint8_t*)data + size);
			mz_free(data);
		}
	}
	return output;
}
