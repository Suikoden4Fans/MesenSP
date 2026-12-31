#pragma once
#include <cstdint>
#include <vector>

namespace Mednafen
{
	//What Mednafen's functions for the save states need. Each variable is saved with its name, so that the states still work after
	//an update of the engine: the order of the variables, and what is new or missing, don't matter.
	struct StateMem
	{
	private:
		struct Section
		{
			const uint8_t* Name;
			uint32_t NameSize;
			const uint8_t* Data;
			uint32_t Size;
		};

		std::vector<Section> _sections;
		size_t _nextSection = 0;

		static bool ReadSection(const uint8_t*& data, const uint8_t* end, Section& section);

	public:
		//Saving
		std::vector<uint8_t>* Out = nullptr;

		//Loading
		bool HasError = false;
		bool Open(const uint8_t* data, uint32_t size);
		bool FindSection(const char* name, const uint8_t*& data, uint32_t& size);

		void SaveSection(const char* name, const void* variables);
		bool LoadSection(const char* name, const void* variables);
	};
}
