//Save states: takes the place of Mednafen's state.cpp
#include <mednafen/mednafen.h>
#include "PsxState.h"

namespace Mednafen
{
	static void Write32(std::vector<uint8_t>& out, uint32_t value)
	{
		const uint8_t bytes[4] = { (uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24) };
		out.insert(out.end(), bytes, bytes + 4);
	}

	static uint32_t Read32(const uint8_t* data)
	{
		return data[0] | (data[1] << 8) | (data[2] << 16) | ((uint32_t)data[3] << 24);
	}

	static void WriteName(std::vector<uint8_t>& out, const char* name)
	{
		const size_t length = std::min<size_t>(strlen(name), 255);
		out.push_back((uint8_t)length);
		out.insert(out.end(), name, name + length);
	}

	static bool IsName(const uint8_t* text, uint32_t size, const char* name)
	{
		return strlen(name) == size && memcmp(text, name, size) == 0;
	}

	//Size of a variable (or of a table). The type 0 is bool, which is saved as 1 byte.
	static uint32_t GetSize(const SFORMAT* var)
	{
		return var->size * (var->repcount + 1);
	}

	static void SaveVariables(std::vector<uint8_t>& out, const SFORMAT* var)
	{
		for(; var->size || var->name; var++) {
			if(!var->size || !var->data) {
				continue;
			}
			if(var->size == ~0U) {
				SaveVariables(out, (const SFORMAT*)var->data);
				continue;
			}

			WriteName(out, var->name);
			Write32(out, GetSize(var));
			const uint8_t* source = (const uint8_t*)var->data;
			for(uint32_t i = 0; i <= var->repcount; i++, source += var->repstride) {
				if(var->type == 0) {
					for(uint32_t j = 0; j < var->size; j++) {
						out.push_back(((const bool*)source)[j] ? 1 : 0);
					}
				} else {
					out.insert(out.end(), source, source + var->size);
				}
			}
		}
	}

	bool StateMem::ReadSection(const uint8_t*& data, const uint8_t* end, Section& section)
	{
		if(end - data < 1 || end - data < 5 + data[0]) {
			return false;
		}
		section.NameSize = data[0];
		section.Name = data + 1;
		data += 1 + section.NameSize;
		section.Size = Read32(data);
		data += 4;
		section.Data = data;
		if((size_t)(end - data) < section.Size) {
			return false;
		}
		data += section.Size;
		return true;
	}

	bool StateMem::Open(const uint8_t* data, uint32_t size)
	{
		const uint8_t* end = data + size;
		_sections.clear();
		_nextSection = 0;
		while(data < end) {
			Section section;
			if(!ReadSection(data, end, section)) {
				return false;
			}
			_sections.push_back(section);
		}
		return true;
	}

	bool StateMem::FindSection(const char* name, const uint8_t*& data, uint32_t& size)
	{
		//They are nearly always read in the same order as they were written
		for(size_t i = 0; i < _sections.size(); i++) {
			const size_t index = (_nextSection + i) % _sections.size();
			if(IsName(_sections[index].Name, _sections[index].NameSize, name)) {
				data = _sections[index].Data;
				size = _sections[index].Size;
				_nextSection = index + 1;
				return true;
			}
		}
		return false;
	}

	void StateMem::SaveSection(const char* name, const void* variables)
	{
		WriteName(*Out, name);
		const size_t sizePosition = Out->size();
		Write32(*Out, 0);
		SaveVariables(*Out, (const SFORMAT*)variables);
		const uint32_t size = (uint32_t)(Out->size() - sizePosition - 4);
		for(int i = 0; i < 4; i++) {
			(*Out)[sizePosition + i] = (uint8_t)(size >> (i * 8));
		}
	}

	bool StateMem::LoadSection(const char* name, const void* variables)
	{
		const uint8_t* data;
		uint32_t size;
		if(!FindSection(name, data, size)) {
			return false;
		}

		//Same thing for the variables
		const uint8_t* const end = data + size;
		const uint8_t* next = data;
		auto load = [&](auto&& self, const SFORMAT* var) -> void {
			for(; var->size || var->name; var++) {
				if(!var->size || !var->data) {
					continue;
				}
				if(var->size == ~0U) {
					self(self, (const SFORMAT*)var->data);
					continue;
				}

				Section found = {};
				bool isFound = next < end && ReadSection(next, end, found) && IsName(found.Name, found.NameSize, var->name);
				if(!isFound) {
					const uint8_t* position = data;
					while(position < end && ReadSection(position, end, found)) {
						if(IsName(found.Name, found.NameSize, var->name)) {
							isFound = true;
							next = position;
							break;
						}
					}
				}

				if(isFound && found.Size == GetSize(var)) {
					uint8_t* target = (uint8_t*)var->data;
					for(uint32_t i = 0; i <= var->repcount; i++, target += var->repstride) {
						const uint8_t* source = found.Data + i * var->size;
						if(var->type == 0) {
							for(uint32_t j = 0; j < var->size; j++) {
								((bool*)target)[j] = source[j] != 0;
							}
						} else {
							memcpy(target, source, var->size);
						}
					}
				}
			}
		};
		load(load, (const SFORMAT*)variables);
		return true;
	}

	bool MDFNSS_StateAction(StateMem* sm, const unsigned load, const bool data_only, const SFORMAT* sf, const char* name, const bool optional) noexcept
	{
		if(!load) {
			sm->SaveSection(name, sf);
			return true;
		}
		if(!sm->LoadSection(name, sf)) {
			if(!optional) {
				sm->HasError = true;
			}
			return false;
		}
		return true;
	}
}
