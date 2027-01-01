// check.cpp - The debugger's disassembler for the 68000 (MdDisUtils: Mega Drive, Sega CD, Saturn, arcade boards), checked against the
// processor itself, and the addresses that the debugger shows for the Z80 (mise run test:m68k-disassembler)
//
// m68k-disassembler-check EXPECTED [--record]
//   1. Text: the 65536 possible instructions, 4 times with random parameters. Each group of 256 has to give the checksum in EXPECTED. They
//      were recorded when the text was the same as the one of GNU binutils (see docs/research/md-verification-findings.md).
//   2. Each instruction is run by the processor (M68kCore) with random registers and a flat memory: its size, and the address that the
//      debugger shows for it, have to be the ones that the processor uses.
//   3. Z80: the addresses of SmsDisUtils have to be the same as the ones of the Master System's debugger, which runs the instruction.

#include "pch.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <set>
#define private public
#define protected public
#include "Shared/Emulator.h"
#include "Debugger/DisassemblyInfo.h"
#undef private
#undef protected
#include "MD/Debugger/MdDisUtils.h"
#include "MD/M68k/M68kCore.h"
#include "MD/MdTypes.h"
#include "SMS/Debugger/SmsDisUtils.h"
#include "SMS/SmsConsole.h"
#include "SMS/SmsMemoryManager.h"
#include "SMS/SmsTypes.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryType.h"
#include "Utilities/CRC32.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/VirtualFile.h"

namespace fs = std::filesystem;

static int _failures = 0;

static void Report(string message)
{
	if(++_failures <= 30) {
		std::cout << "FAIL " << message << "\n";
	}
}

static DisassemblyInfo CreateInfo(CpuType cpuType, const uint8_t* bytes, uint8_t size)
{
	DisassemblyInfo info;
	info._cpuType = cpuType;
	info._opSize = size;
	info._flags = 0;
	info._initialized = true;
	memcpy(info._byteCode, bytes, 10);
	return info;
}

static DisassemblyInfo CreateInfo(const uint16_t* words)
{
	uint8_t bytes[10];
	for(int i = 0; i < 5; i++) {
		bytes[i * 2] = words[i] >> 8;
		bytes[i * 2 + 1] = (uint8_t)words[i];
	}
	return CreateInfo(CpuType::MdM68k, bytes, MdDisUtils::GetOpSize(words[0]));
}

static string GetText(const uint16_t* words, uint32_t address, EmuSettings* settings)
{
	DisassemblyInfo info = CreateInfo(words);
	string text;
	MdDisUtils::GetDisassembly(info, text, address, nullptr, settings);
	return text;
}

//(mt19937 gives the same numbers everywhere)
static void SetRandomParameters(uint16_t* words, std::mt19937& random)
{
	for(int i = 1; i < 5; i++) {
		words[i] = (uint16_t)random();
		if(random() % 3 == 0) {
			words[i] = (int16_t)(int8_t)random();
		}
	}
}

static bool CheckText(string listFile, bool record, EmuSettings* settings)
{
	std::mt19937 random(1);
	vector<string> checksums;
	for(uint32_t group = 0; group < 256; group++) {
		string text;
		for(int i = 0; i < 4; i++) {
			for(uint32_t opCode = group << 8; opCode < (group + 1) << 8; opCode++) {
				uint16_t words[5] = { (uint16_t)opCode };
				SetRandomParameters(words, random);
				text += GetText(words, opCode * 16, settings) + "\n";
			}
		}
		checksums.push_back(HexUtilities::ToHex((uint8_t)group) + " " + HexUtilities::ToHex32(CRC32::GetCRC((uint8_t*)text.data(), text.size())));
	}

	if(record) {
		std::ofstream out(listFile);
		out << "# Checksums of the text of the 68000's instructions (first byte, checksum), written by m68k-disassembler-check --record\n";
		for(string& line : checksums) {
			out << line << "\n";
		}
		std::cout << "256 checksums recorded\n";
		return true;
	}

	std::ifstream list(listFile);
	string line;
	size_t index = 0;
	while(std::getline(list, line)) {
		if(!line.empty() && line[0] != '#') {
			if(index >= checksums.size() || checksums[index] != line) {
				Report("text of the instructions " + line.substr(0, 2) + "xx");
			}
			index++;
		}
	}
	if(index != 256) {
		Report("the list of the expected checksums isn't complete");
	}
	std::cout << "text: 65536 instructions, 4 times\n";
	return true;
}

//The processor with 16 MB of memory. It remembers the bytes that the instruction uses.
class FlatCpu final : public M68kCore
{
public:
	vector<uint8_t> Memory = vector<uint8_t>(0x1000000);
	std::set<uint32_t> Accesses;
	uint32_t AccessCount = 0;
	uint32_t LastWrites[2] = {};

	void Idle(uint32_t clocks) override {}
	void Wait(uint32_t clocks) override {}

	void AddAccess(bool upper, bool lower, uint32_t address)
	{
		address &= 0xFFFFFE;
		if(upper) {
			Accesses.insert(address);
		}
		if(lower) {
			Accesses.insert(address | 1);
		}
		AccessCount++;
	}

	uint16_t BusRead(bool upper, bool lower, uint32_t address, M68kAccess accessType) override
	{
		if(accessType != M68kAccess::Program) {
			AddAccess(upper, lower, address);
		}
		return Peek(address);
	}

	void BusWrite(bool upper, bool lower, uint32_t address, uint16_t data, M68kAccess accessType) override
	{
		AddAccess(upper, lower, address);
		address &= 0xFFFFFE;
		if(upper) {
			Memory[address] = data >> 8;
		}
		if(lower) {
			Memory[address | 1] = (uint8_t)data;
		}
	}

	uint16_t Peek(uint32_t address) override
	{
		address &= 0xFFFFFE;
		return (Memory[address] << 8) | Memory[address | 1];
	}

	uint32_t PeekLong(uint32_t address) { return (Peek(address) << 16) | Peek(address + 2); }

	void SetWord(uint32_t address, uint16_t value)
	{
		Memory[address & 0xFFFFFF] = value >> 8;
		Memory[(address + 1) & 0xFFFFFF] = (uint8_t)value;
	}
};

static void CheckInstructions(EmuSettings* settings)
{
	constexpr uint32_t ProgramAddress = 0x412340;
	constexpr uint32_t HandlerAddress = 0x300000;
	constexpr uint32_t Stack = 0x200000;

	std::mt19937 random(2);
	FlatCpu cpu;
	cpu.PowerOn();
	auto setVectors = [&]() {
		for(uint32_t i = 0; i < 256; i++) {
			cpu.SetWord(i * 4, HandlerAddress >> 16);
			cpu.SetWord(i * 4 + 2, HandlerAddress + i * 8);
		}
	};
	setVectors();

	uint32_t checkedSizes = 0;
	uint32_t checkedAddresses = 0;
	uint32_t illegal = 0;
	for(uint32_t opCode = 0; opCode < 0x10000; opCode++) {
		uint32_t checked = 0;
		for(int attempt = 0; attempt < 40 && checked < 4; attempt++) {
			uint16_t words[5] = { (uint16_t)opCode };
			SetRandomParameters(words, random);
			string text = GetText(words, ProgramAddress, settings);
			bool isIllegal = text.compare(0, 7, "ILLEGAL") == 0 || text.compare(0, 4, "LINE") == 0;
			if(opCode == 0x4E70 || opCode == 0x4E72) {
				break; //RESET, STOP
			}

			M68kRegisters regs = {};
			for(int i = 0; i < 8; i++) {
				regs.D[i] = random() % 3 ? (uint32_t)random() : (int32_t)(int16_t)random();
			}
			for(int i = 0; i < 7; i++) {
				regs.A[i] = random() & ~1;
			}
			regs.Ssp = Stack + (random() & 0xFFE);
			regs.Usp = random() & ~1;
			regs.Sr = 0x2700 | (random() & 0x1F);
			regs.Pc = ProgramAddress + 4;
			regs.Ir = words[0];
			regs.Irc = words[1];

			DisassemblyInfo info = CreateInfo(words);
			MdM68kState state = {};
			memcpy(state.D, regs.D, sizeof(state.D));
			memcpy(state.A, regs.A, sizeof(regs.A));
			state.A[7] = regs.Ssp;
			state.PC = ProgramAddress;
			EffectiveAddressInfo address = MdDisUtils::GetEffectiveAddress(info, state);

			bool isMovem = text.compare(0, 5, "MOVEM") == 0;
			bool isMovep = text.compare(0, 5, "MOVEP") == 0;
			bool isJump = text.compare(0, 3, "JMP") == 0 || text.compare(0, 3, "JSR") == 0;
			if(isMovem && !words[1]) {
				continue; //No register
			}
			if((address.ValueSize > 1 || isJump) && (address.Address & 1)) {
				continue; //Address error
			}

			for(int i = 0; i < 8; i++) {
				cpu.SetWord(ProgramAddress + i * 2, i < 5 ? words[i] : 0x4E71);
			}
			for(uint32_t i = 0; i < 16; i += 2) {
				//Values for the instructions that read the stack (even addresses)
				cpu.SetWord(regs.Ssp + i, (uint16_t)(random() & 0x3FFE));
			}
			if(!cpu.Accesses.empty() && *cpu.Accesses.begin() < 0x400) {
				setVectors(); //The last instruction has changed them
			}
			cpu.SetRegisters(regs);
			cpu.Accesses.clear();
			cpu.AccessCount = 0;
			cpu.Step();
			M68kRegisters after = cpu.GetRegisters();
			uint32_t pc = cpu.GetInstructionPc();
			bool isException = pc >= HandlerAddress && pc < HandlerAddress + 0x800;
			string name = HexUtilities::ToHex((uint16_t)opCode) + " " + text;

			if(isIllegal) {
				uint32_t vector = (opCode >> 12) == 0xA ? 10 : ((opCode >> 12) == 0xF ? 11 : 4);
				if(pc != HandlerAddress + vector * 8) {
					Report(name + ": the processor runs it");
				}
				illegal++;
				break;
			} else if(isException && pc == HandlerAddress + 4 * 8 && opCode != 0x4AFC) {
				Report(name + ": illegal for the processor");
				break;
			} else if(isException && pc == HandlerAddress + 3 * 8) {
				continue; //Address error (jumps to an odd address, second operand)
			}

			//Size
			uint32_t next = ProgramAddress + info.GetOpSize();
			bool isCall = text.compare(0, 3, "JSR") == 0 || text.compare(0, 3, "BSR") == 0;
			bool isReturn = opCode == 0x4E73 || opCode == 0x4E75 || opCode == 0x4E77;
			bool isBranch = (opCode >> 12) == 6 || (opCode & 0xF0F8) == 0x50C8 || text.compare(0, 3, "JMP") == 0;
			if(isCall) {
				if(cpu.PeekLong(after.Ssp) != next) {
					Report(name + ": returns to " + HexUtilities::ToHex32(cpu.PeekLong(after.Ssp)) + ", expected " + HexUtilities::ToHex32(next));
				}
				checkedSizes++;
			} else if(isException) {
				//TRAP, TRAPV, CHK, division by 0: the next instruction is on the stack
				if(opCode != 0x4AFC && cpu.PeekLong(after.Ssp + 2) != next) {
					Report(name + ": exception returns to " + HexUtilities::ToHex32(cpu.PeekLong(after.Ssp + 2)) + ", expected " + HexUtilities::ToHex32(next));
				}
				checkedSizes++;
			} else if(isBranch) {
				//The text has the address of the jump
				size_t position = text.rfind('$');
				if(pc != next && text.compare(0, 3, "JMP") != 0 && position != string::npos && pc != (uint32_t)std::stoul(text.substr(position + 1), nullptr, 16)) {
					Report(name + ": jumps to " + HexUtilities::ToHex32(pc));
				}
			} else if(!isReturn) {
				if(pc != next) {
					Report(name + ": next instruction at " + HexUtilities::ToHex32(pc) + ", expected " + HexUtilities::ToHex32(next));
				}
				checkedSizes++;
			}

			//Address
			if(address.Address < 0) {
				bool usesStack = isCall || isReturn || isException || (opCode & 0xFFF0) == 0x4E50; //LINK, UNLK
				bool changesStatus = (opCode & 0xF5BF) == 0x003C || (opCode & 0xFDC0) == 0x44C0; //To CCR or SR: the processor reads the next word again
				if(cpu.AccessCount && !usesStack && !changesStatus) {
					Report(name + ": uses the memory, no address is shown");
				}
			} else if(address.ValueSize > 0) {
				uint32_t count = isMovep ? 1 : address.ValueSize;
				for(uint32_t i = 0; i < count; i++) {
					if(!cpu.Accesses.count((uint32_t)(address.Address + i) & 0xFFFFFF)) {
						Report(name + ": doesn't use the address " + HexUtilities::ToHex32((uint32_t)address.Address) + ", but " + (cpu.Accesses.empty() ? "nothing" : HexUtilities::ToHex32(*cpu.Accesses.begin())));
						break;
					}
				}
				checkedAddresses++;
			} else {
				uint32_t result;
				if(isJump) {
					result = pc;
				} else if(text.compare(0, 3, "PEA") == 0) {
					result = cpu.PeekLong(after.Ssp);
				} else {
					uint8_t reg = (opCode >> 9) & 7; //LEA
					result = reg == 7 ? after.Ssp : after.A[reg];
				}
				if((result & 0xFFFFFF) != address.Address) {
					Report(name + ": address " + HexUtilities::ToHex32(result) + ", shown: " + HexUtilities::ToHex32((uint32_t)address.Address));
				}
				checkedAddresses++;
			}
			checked++;
		}
	}
	std::cout << "processor: " << checkedSizes << " sizes and " << checkedAddresses << " addresses, " << illegal << " illegal instructions\n";
}

static void CheckZ80(Emulator& emu, fs::path folder)
{
	fs::path rom = folder / "empty.sms";
	vector<char> empty(0x8000);
	std::ofstream(rom, std::ios::binary).write(empty.data(), empty.size());
	if(!emu.LoadRom(VirtualFile(rom.string()), VirtualFile(), false) || emu.GetConsoleType() != ConsoleType::Sms) {
		Report("the program for the Z80 isn't loaded");
		return;
	}
	SmsConsole* console = (SmsConsole*)emu.GetConsoleUnsafe();
	uint8_t* ram = (uint8_t*)emu.GetMemory(MemoryType::SmsWorkRam).Memory;

	std::mt19937 random(3);
	uint32_t checked = 0;
	const vector<vector<uint8_t>> prefixes = { {}, { 0xCB }, { 0xED }, { 0xDD }, { 0xFD }, { 0xDD, 0xCB }, { 0xFD, 0xCB } };
	for(const vector<uint8_t>& prefix : prefixes) {
		for(int opCode = 0; opCode < 256; opCode++) {
			if(prefix.size() < 2 && (opCode == 0xCB || opCode == 0xDD || opCode == 0xED || opCode == 0xFD) && (prefix.empty() || prefix[0] >= 0xDD)) {
				continue; //Another prefix
			}
			for(int i = 0; i < 20; i++) {
				uint8_t bytes[10] = {};
				for(uint8_t& value : bytes) {
					value = (uint8_t)random();
				}
				std::copy(prefix.begin(), prefix.end(), bytes);
				bytes[prefix.size() == 2 ? 3 : prefix.size()] = (uint8_t)opCode;
				memcpy(ram, bytes, sizeof(bytes));

				SmsCpuState state = {};
				state.PC = 0xC000;
				for(uint8_t* reg : { &state.A, &state.B, &state.C, &state.D, &state.E, &state.H, &state.L, &state.IXL, &state.IXH, &state.IYL, &state.IYH }) {
					*reg = (uint8_t)random();
				}
				state.SP = (uint16_t)random();

				DisassemblyInfo info = CreateInfo(CpuType::Sms, bytes, 6);
				EffectiveAddressInfo expected = SmsDisUtils::GetEffectiveAddress(info, console, state);
				EffectiveAddressInfo actual = SmsDisUtils::GetEffectiveAddress(info, state);
				bool isEd = prefix.size() == 1 && prefix[0] == 0xED;
				bool isMain = prefix.empty() || (prefix.size() == 1 && prefix[0] >= 0xDD && !isEd);
				bool isPort = expected.Address >= 0 && expected.Type == MemoryType::SmsPort;
				bool isBlock = isEd && opCode >= 0xA0 && opCode < 0xC0;
				bool isJump = isMain && (SmsDisUtils::IsUnconditionalJump((uint8_t)opCode) || SmsDisUtils::IsConditionalJump((uint8_t)opCode));
				bool isReturn = isEd && (opCode & 0xC7) == 0x45;
				if(isPort || isBlock || isJump || isReturn) {
					expected = {}; //Not shown
				}
				if(isMain && opCode == 0xE3) {
					expected.ValueSize = 2; //EX (SP),HL: the last byte is written first
				}
				if(actual.Address != expected.Address || (expected.Address >= 0 && actual.ValueSize != expected.ValueSize)) {
					string name;
					SmsDisUtils::GetDisassembly(info, name, 0xC000, nullptr, emu.GetSettings());
					Report("Z80 " + name + ": address " + HexUtilities::ToHex32((uint32_t)actual.Address) + ", " + std::to_string(actual.ValueSize) + " bytes, expected " + HexUtilities::ToHex32((uint32_t)expected.Address) + ", " + std::to_string(expected.ValueSize) + " bytes");
					break;
				}
				checked++;
			}
		}
	}
	std::cout << "Z80: " << checked << " instructions\n";
}

int main(int argc, char** argv)
{
	if(argc < 2) {
		std::cerr << "m68k-disassembler-check EXPECTED [--record]\n";
		return 2;
	}
	fs::path home = fs::temp_directory_path() / ("m68k-disassembler-check-" + std::to_string(std::random_device {}()));
	fs::create_directories(home);
	FolderUtilities::SetHomeFolder(home.string());
	{
		Emulator emu;
		emu.GetSettings()->SetFlag(EmulationFlags::TestMode);
		emu.Initialize(false);
		emu._isRunAheadFrame = true;
		bool record = argc > 2 && string(argv[2]) == "--record";
		CheckText(argv[1], record, emu.GetSettings());
		if(!record) {
			CheckInstructions(emu.GetSettings());
			CheckZ80(emu, home);
		}
		emu.Release();
	}
	fs::remove_all(home);
	std::cout << (_failures ? std::to_string(_failures) + " failed\n" : "all passed\n");
	return _failures ? 1 : 0;
}
