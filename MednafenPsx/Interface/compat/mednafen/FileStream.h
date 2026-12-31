#pragma once
//The memory cards are saved by the application: this class takes the place of Mednafen's, for functions that are never called

#include <mednafen/types.h>

namespace Mednafen
{
	class FileStream
	{
	public:
		enum
		{
			MODE_READ = 0,
			MODE_WRITE_INPLACE
		};

		FileStream(const std::string&, int) {}
		uint64 size() { return 0; }
		uint64 read(void*, uint64) { return 0; }
		void write(const void*, uint64) {}
		void close() {}
	};
}
