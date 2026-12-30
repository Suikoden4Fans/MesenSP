//Asks the core for the same things as the application's memory viewer (UI/Debugger/HexEditorDataProvider.cs) and the debugger's tooltips, for
//all the memories of the console that is running, from the first to the last byte that can be shown. Used by the checks of the consoles.

#pragma once
#include <iostream>
#include "Debugger/CdlManager.h"
#include "Debugger/Debugger.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/MemoryAccessCounter.h"
#include "Debugger/MemoryDumper.h"
#include "Shared/Emulator.h"
#include "Utilities/HexUtilities.h"

class MemoryWindowCheck
{
private:
	static constexpr uint32_t WindowSize = 0x300; //48 lines of 16 bytes
	static constexpr uint32_t MaxWindows = 4096; //Of each memory

	static string GetText(AddressInfo addr) { return "memory " + std::to_string((int)addr.Type) + ", address " + HexUtilities::ToHex32((uint32_t)addr.Address); }

public:
	//The console must not run at the same time
	static bool Run(Emulator& emu)
	{
		Debugger* debugger = emu.InternalGetDebugger();
		MemoryDumper* dumper = debugger->GetMemoryDumper();
		MemoryAccessCounter* counter = debugger->GetMemoryAccessCounter();
		vector<CpuType> cpus = emu.GetConsole()->GetCpuTypes();
		int errors = 0;
		auto addError = [&](string message) {
			if(++errors <= 10) {
				std::cout << "  " << message << "\n";
			}
		};

		int memoryCount = 0;
		for(int i = 0; i < DebugUtilities::GetMemoryTypeCount(); i++) {
			MemoryType type = (MemoryType)i;
			uint32_t size = dumper->GetMemorySize(type);
			if(size == 0) {
				continue;
			}
			memoryCount++;
			bool isRelative = DebugUtilities::IsRelativeMemory(type);
			uint32_t step = std::max(WindowSize, (size / MaxWindows) & ~0x0F);
			vector<uint32_t> positions;
			for(uint64_t position = 0; position < size; position += step) {
				positions.push_back((uint32_t)position);
			}
			positions.push_back(size > WindowSize ? size - WindowSize : 0);

			for(uint32_t start : positions) {
				uint32_t length = std::min(WindowSize, size - start);
				vector<uint8_t> values(length);
				vector<uint8_t> flags(length);
				vector<AddressCounters> counters(length);
				dumper->GetMemoryValues(type, start, start + length - 1, values.data());
				counter->GetAccessCounts(start, length, type, counters.data());
				debugger->GetCdlManager()->GetCdlData(start, length, type, flags.data());

				if(isRelative) {
					//Each byte is the one of another memory, with the same information
					for(uint32_t j = 0; j < length; j += 13) {
						AddressInfo addr = { (int32_t)(start + j), type };
						AddressInfo absAddr = debugger->GetAbsoluteAddress(addr);
						if(absAddr.Address < 0) {
							continue;
						}
						if((uint32_t)absAddr.Address >= dumper->GetMemorySize(absAddr.Type)) {
							addError(GetText(addr) + ": outside of its " + GetText(absAddr));
							continue;
						}
						AddressCounters absCounters = {};
						counter->GetAccessCounts(absAddr.Address, 1, absAddr.Type, &absCounters);
						if(memcmp(&absCounters, &counters[j], sizeof(absCounters)) != 0) {
							addError(GetText(addr) + ": other counters than " + GetText(absAddr));
						}
						if(dumper->GetMemoryValue(absAddr.Type, absAddr.Address) != values[j]) {
							addError(GetText(addr) + ": other value than " + GetText(absAddr));
						}
					}
				} else {
					for(CpuType cpu : cpus) {
						AddressInfo addr = { (int32_t)start, type };
						AddressInfo relAddr = debugger->GetRelativeAddress(addr, cpu);
						if(relAddr.Address >= 0) {
							AddressInfo absAddr = debugger->GetAbsoluteAddress(relAddr);
							if(absAddr.Address != addr.Address || absAddr.Type != addr.Type) {
								addError(GetText(addr) + ": is at " + GetText(relAddr) + ", which is " + GetText(absAddr));
							}
						}
					}
				}
			}
		}
		if(errors > 10) {
			std::cout << "  ... " << errors << " errors\n";
		}
		return errors == 0 && memoryCount > 1;
	}
};
