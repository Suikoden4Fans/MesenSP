#pragma once
#include "pch.h"
#include "miniz.h"

class CompressionHelper
{
public:
	static void Compress(const uint8_t* data, size_t dataSize, int compressionLevel, vector<uint8_t>& output)
	{
		unsigned long compressedSize = compressBound((unsigned long)dataSize);
		uint8_t* compressedData = new uint8_t[compressedSize];
		compress2(compressedData, &compressedSize, data, (unsigned long)dataSize, compressionLevel);

		uint32_t size = (uint32_t)compressedSize;
		uint32_t originalSize = (uint32_t)dataSize;
		output.insert(output.end(), (char*)&originalSize, (char*)&originalSize + sizeof(uint32_t));
		output.insert(output.end(), (char*)&size, (char*)&size + sizeof(uint32_t));
		output.insert(output.end(), (char*)compressedData, (char*)compressedData + compressedSize);
		delete[] compressedData;
	}

	static bool Decompress(const uint8_t* input, size_t inputSize, vector<uint8_t>& output)
	{
		uint32_t decompressedSize;
		uint32_t compressedSize;
		if(inputSize < sizeof(uint32_t) * 2) {
			return false;
		}

		memcpy(&decompressedSize, input, sizeof(uint32_t));
		memcpy(&compressedSize, input + sizeof(uint32_t), sizeof(uint32_t));

		if(decompressedSize >= 1024 * 1024 * 100 || compressedSize >= 1024 * 1024 * 100) {
			//Limit to 100mb the data's size
			return false;
		}

		output.resize(decompressedSize, 0);

		unsigned long decompSize = decompressedSize;
		if(uncompress(output.data(), &decompSize, input + sizeof(uint32_t) * 2, (unsigned long)inputSize - sizeof(uint32_t) * 2) != MZ_OK) {
			return false;
		}

		return true;
	}
};