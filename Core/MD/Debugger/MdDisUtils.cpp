#include "pch.h"
#include "MD/Debugger/MdDisUtils.h"
#include "MD/MdTypes.h"
#include "Debugger/DebugUtilities.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/MemoryDumper.h"
#include "Debugger/LabelManager.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryType.h"
#include "Utilities/FastString.h"
#include "Utilities/HexUtilities.h"

namespace
{
	//The 12 kinds of operands (M68000 Family Programmer's Reference Manual, chapter 2)
	enum class Mode : uint8_t
	{
		DataReg,
		AddressReg,
		Indirect, //(A0)
		PostIncrement, //(A0)+
		PreDecrement, //-(A0)
		Displacement, //$10(A0)
		Index, //$10(A0,D0.W)
		AbsoluteShort,
		AbsoluteLong,
		PcDisplacement,
		PcIndex,
		Immediate
	};

	constexpr uint16_t MemoryAlterable = 0x1FC; //Everything in the memory except what depends on PC
	constexpr uint16_t DataAlterable = MemoryAlterable | 0x001;
	constexpr uint16_t Alterable = DataAlterable | 0x002;
	constexpr uint16_t ControlAlterable = 0x1E4; //Without (A0)+ and -(A0)
	constexpr uint16_t Control = ControlAlterable | 0x600;
	constexpr uint16_t DataOperand = 0xFFD; //Everything except the address registers
	constexpr uint16_t AnyOperand = 0xFFF;

	constexpr uint16_t PostIncrementBit = 0x008;
	constexpr uint16_t PreDecrementBit = 0x010;
	constexpr uint16_t ImmediateBit = 0x800;

	constexpr const char* DataRegs[8] = { "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7" };
	constexpr const char* AddressRegs[8] = { "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7" };
	constexpr const char* Conditions[16] = { "T", "F", "HI", "LS", "CC", "CS", "NE", "EQ", "VC", "VS", "PL", "MI", "GE", "LT", "GT", "LE" };

	//Decodes one instruction: its text, its size, and the memory that it uses
	class M68kInstruction final
	{
	private:
		uint16_t _words[5] = {};
		uint32_t _address = 0;
		uint8_t _wordCount = 1;
		bool _isIllegal = false;

		LabelManager* _labels = nullptr;
		MemoryType _memType = MemoryType::None;
		FastString _text;

		struct Operand
		{
			Mode Type = Mode::DataReg;
			uint8_t Reg = 0;
			uint8_t Size = 0;
			uint32_t Value = 0; //Displacement, address, or extension word of an index
			uint32_t Pc = 0;
		};

		//The first operand in the memory
		Operand _memory;
		bool _hasMemory = false;

		uint16_t ReadWord()
		{
			uint16_t value = _wordCount < 5 ? _words[_wordCount] : 0;
			_wordCount++;
			return value;
		}

		uint32_t ReadLong()
		{
			uint32_t value = ReadWord() << 16;
			return value | ReadWord();
		}

		uint32_t GetPc() { return _address + _wordCount * 2; }

		void WriteAddress(uint32_t addr)
		{
			addr &= 0xFFFFFF;
			string label;
			if(_labels) {
				AddressInfo info = { (int32_t)addr, _memType };
				label = _labels->GetLabel(info);
				if(label.size() > 2 && label.compare(label.size() - 2, 2, "+0") == 0) {
					//First byte of a name for several bytes: registers have 16 or 32 bits
					label.resize(label.size() - 2);
				}
			}
			if(label.empty()) {
				_text.WriteAll('$', HexUtilities::ToHex24(addr));
			} else {
				_text.Write(label, true);
			}
		}

		void WriteHex(uint32_t value)
		{
			_text.WriteAll('$', value > 0xFF ? HexUtilities::ToHex((uint16_t)value) : HexUtilities::ToHex((uint8_t)value));
		}

		void WriteSigned(int32_t value)
		{
			if(value < 0) {
				_text.Write('-');
			}
			WriteHex(std::abs(value));
		}

		void WriteImmediate(uint8_t size)
		{
			_text.Write("#$");
			switch(size) {
				case 1: _text.WriteAll(HexUtilities::ToHex((uint8_t)ReadWord())); break;
				case 2: _text.WriteAll(HexUtilities::ToHex(ReadWord())); break;
				default: _text.WriteAll(HexUtilities::ToHex32(ReadLong())); break;
			}
		}

		void WriteIndexRegister(uint16_t extension)
		{
			_text.WriteAll((extension & 0x8000) ? AddressRegs[(extension >> 12) & 7] : DataRegs[(extension >> 12) & 7], (extension & 0x0800) ? ".L" : ".W");
		}

		//bits: mode and register (the 6 lowest bits of most instructions). size: of the value, 0 if only the address is used
		void WriteOperand(uint8_t bits, uint8_t size, uint16_t allowed)
		{
			uint8_t type = (bits >> 3) & 7;
			uint8_t reg = bits & 7;
			if(type == 7) {
				type += reg;
				if(reg > 4) {
					_isIllegal = true;
					return;
				}
			}
			if(!(allowed & (1 << type)) || (type == (uint8_t)Mode::AddressReg && size == 1)) {
				_isIllegal = true;
				return;
			}

			Operand operand;
			operand.Type = (Mode)type;
			operand.Reg = reg;
			operand.Size = size;
			operand.Pc = GetPc();
			switch(operand.Type) {
				case Mode::DataReg: _text.Write(DataRegs[reg]); return;
				case Mode::AddressReg: _text.Write(AddressRegs[reg]); return;
				case Mode::Immediate: WriteImmediate(size); return;

				case Mode::Indirect: _text.WriteAll('(', AddressRegs[reg], ')'); break;
				case Mode::PostIncrement: _text.WriteAll('(', AddressRegs[reg], ")+"); break;
				case Mode::PreDecrement: _text.WriteAll("-(", AddressRegs[reg], ')'); break;

				case Mode::Displacement:
					operand.Value = (int16_t)ReadWord();
					WriteSigned((int32_t)operand.Value);
					_text.WriteAll('(', AddressRegs[reg], ')');
					break;

				case Mode::Index:
					operand.Value = ReadWord();
					if((uint8_t)operand.Value) {
						WriteSigned((int8_t)operand.Value);
					}
					_text.WriteAll('(', AddressRegs[reg], ',');
					WriteIndexRegister((uint16_t)operand.Value);
					_text.Write(')');
					break;

				case Mode::AbsoluteShort:
					operand.Value = (int16_t)ReadWord();
					_text.Write('(');
					WriteAddress(operand.Value);
					_text.Write(").W");
					break;

				case Mode::AbsoluteLong:
					operand.Value = ReadLong();
					_text.Write('(');
					WriteAddress(operand.Value);
					_text.Write(").L");
					break;

				case Mode::PcDisplacement:
					operand.Value = (int16_t)ReadWord();
					WriteAddress(operand.Pc + operand.Value);
					_text.Write("(PC)");
					break;

				case Mode::PcIndex:
					operand.Value = ReadWord();
					WriteAddress(operand.Pc + (int8_t)operand.Value);
					_text.Write("(PC,");
					WriteIndexRegister((uint16_t)operand.Value);
					_text.Write(')');
					break;
			}

			if(!_hasMemory) {
				_memory = operand;
				_hasMemory = true;
			}
		}

		void WriteName(const char* name, uint8_t size = 0)
		{
			_text.Write(name);
			switch(size) {
				case 1: _text.Write(".B "); break;
				case 2: _text.Write(".W "); break;
				case 4: _text.Write(".L "); break;
				default: _text.Write(' '); break;
			}
		}

		void WriteRegisterList(uint16_t mask, bool isReversed)
		{
			if(isReversed) {
				uint16_t reversed = 0;
				for(int i = 0; i < 16; i++) {
					reversed |= ((mask >> i) & 1) << (15 - i);
				}
				mask = reversed;
			}
			if(!mask) {
				_text.Write("#0");
				return;
			}

			bool isFirst = true;
			for(int bank = 0; bank < 2; bank++) {
				const char* const* names = bank ? AddressRegs : DataRegs;
				uint8_t regs = (uint8_t)(mask >> (bank * 8));
				for(int i = 0; i < 8; i++) {
					if(!(regs & (1 << i))) {
						continue;
					}
					int last = i;
					while(last < 7 && (regs & (2 << last))) {
						last++;
					}
					if(!isFirst) {
						_text.Write('/');
					}
					isFirst = false;
					_text.Write(names[i]);
					if(last > i) {
						_text.WriteAll('-', names[last]);
					}
					i = last;
				}
			}
		}

		//Two data registers, or -(An) for both
		void WriteExtended(const char* name, uint8_t size, uint16_t opCode)
		{
			WriteName(name, name[3] == 'X' ? size : 0); //(ABCD and SBCD only exist for bytes)
			uint8_t mode = (opCode & 0x08) ? 0x20 : 0;
			WriteOperand(mode | (opCode & 7), size, AnyOperand);
			_text.Write(',');
			WriteOperand(mode | ((opCode >> 9) & 7), size, AnyOperand);
		}

		//ADD, AND, OR, SUB: between a data register and the operand
		void WriteArithmetic(const char* name, uint16_t opCode, uint16_t allowedSource)
		{
			uint8_t size = 1 << ((opCode >> 6) & 3);
			WriteName(name, size);
			if(opCode & 0x0100) {
				_text.WriteAll(DataRegs[(opCode >> 9) & 7], ',');
				WriteOperand(opCode & 0x3F, size, MemoryAlterable);
			} else {
				WriteOperand(opCode & 0x3F, size, allowedSource);
				_text.WriteAll(',', DataRegs[(opCode >> 9) & 7]);
			}
		}

		void DecodeBitsAndImmediates(uint16_t opCode)
		{
			static constexpr const char* bitNames[4] = { "BTST", "BCHG", "BCLR", "BSET" };
			uint8_t type = (opCode >> 6) & 3;
			uint8_t reg = (opCode >> 9) & 7;

			if((opCode & 0x0138) == 0x0108) {
				uint8_t size = (type & 1) ? 4 : 2;
				WriteName("MOVEP", size);
				if(type & 2) {
					_text.WriteAll(DataRegs[reg], ',');
					WriteOperand(0x28 | (opCode & 7), 1, AnyOperand);
				} else {
					WriteOperand(0x28 | (opCode & 7), 1, AnyOperand);
					_text.WriteAll(',', DataRegs[reg]);
				}
			} else if((opCode & 0x0100) || reg == 4) {
				//One bit: a byte of the memory, or a data register with 32 bits
				bool isRegister = !(opCode & 0x38);
				WriteName(bitNames[type], isRegister ? 4 : 1);
				if(opCode & 0x0100) {
					_text.Write(DataRegs[reg]);
				} else {
					_text.WriteAll('#', std::to_string((uint8_t)ReadWord()));
				}
				_text.Write(',');
				uint16_t allowed = type ? DataAlterable : DataOperand;
				if(!type && !(opCode & 0x0100)) {
					allowed &= ~ImmediateBit;
				}
				WriteOperand(opCode & 0x3F, isRegister ? 4 : 1, allowed);
			} else {
				static constexpr const char* names[8] = { "ORI", "ANDI", "SUBI", "ADDI", "", "EORI", "CMPI", "" };
				if(type == 3 || reg == 7) {
					_isIllegal = true;
					return;
				}
				uint8_t size = 1 << type;
				if((opCode & 0x3F) == 0x3C && type < 2 && (reg == 0 || reg == 1 || reg == 5)) {
					WriteName(names[reg]);
					WriteImmediate(size);
					_text.Write(type ? ",SR" : ",CCR");
					return;
				}
				WriteName(names[reg], size);
				WriteImmediate(size);
				_text.Write(',');
				WriteOperand(opCode & 0x3F, size, DataAlterable);
			}
		}

		void DecodeMove(uint16_t opCode, uint8_t size)
		{
			uint8_t targetMode = (opCode >> 6) & 7;
			uint8_t targetReg = (opCode >> 9) & 7;
			WriteName(targetMode == 1 ? "MOVEA" : "MOVE", size);
			WriteOperand(opCode & 0x3F, size, AnyOperand);
			_text.Write(',');
			WriteOperand((targetMode << 3) | targetReg, size, Alterable);
		}

		void DecodeMiscellaneous(uint16_t opCode)
		{
			uint8_t reg = opCode & 7;
			uint8_t operand = opCode & 0x3F;
			uint8_t type = (opCode >> 6) & 3;

			if(opCode & 0x0100) {
				if(type == 3) {
					WriteName("LEA");
					WriteOperand(operand, 0, Control);
					_text.WriteAll(',', AddressRegs[(opCode >> 9) & 7]);
				} else if(type == 2) {
					WriteName("CHK", 2);
					WriteOperand(operand, 2, DataOperand);
					_text.WriteAll(',', DataRegs[(opCode >> 9) & 7]);
				} else {
					_isIllegal = true;
				}
				return;
			}

			switch((opCode >> 9) & 7) {
				case 0:
				case 1:
				case 2:
				case 3: {
					static constexpr const char* names[4] = { "NEGX", "CLR", "NEG", "NOT" };
					uint8_t index = (opCode >> 9) & 3;
					if(type < 3) {
						WriteName(names[index], 1 << type);
						WriteOperand(operand, 1 << type, DataAlterable);
					} else if(index == 0) {
						WriteName("MOVE");
						_text.Write("SR,");
						WriteOperand(operand, 2, DataAlterable);
					} else if(index >= 2) {
						WriteName("MOVE");
						WriteOperand(operand, 2, DataOperand);
						_text.Write(index == 2 ? ",CCR" : ",SR");
					} else {
						_isIllegal = true;
					}
					break;
				}

				case 4:
					if(type == 0) {
						WriteName("NBCD");
						WriteOperand(operand, 1, DataAlterable);
					} else if(type == 1) {
						if(operand < 8) {
							WriteName("SWAP");
							_text.Write(DataRegs[reg]);
						} else {
							WriteName("PEA");
							WriteOperand(operand, 0, Control);
						}
					} else if(operand < 8) {
						WriteName("EXT", type == 3 ? 4 : 2);
						_text.Write(DataRegs[reg]);
					} else {
						DecodeMovem(opCode, type == 3 ? 4 : 2, true);
					}
					break;

				case 5:
					if(type < 3) {
						WriteName("TST", 1 << type);
						WriteOperand(operand, 1 << type, DataAlterable);
					} else if(opCode == 0x4AFC) {
						_text.Write("ILLEGAL");
					} else {
						WriteName("TAS");
						WriteOperand(operand, 1, DataAlterable);
					}
					break;

				case 6:
					if(type >= 2) {
						DecodeMovem(opCode, type == 3 ? 4 : 2, false);
					} else {
						_isIllegal = true;
					}
					break;

				case 7:
					if(type >= 2) {
						WriteName(type == 2 ? "JSR" : "JMP");
						WriteOperand(operand, 0, Control);
					} else if(type == 1) {
						DecodeControl(opCode);
					} else {
						_isIllegal = true;
					}
					break;
			}
		}

		void DecodeMovem(uint16_t opCode, uint8_t size, bool toMemory)
		{
			uint16_t mask = ReadWord();
			uint8_t operand = opCode & 0x3F;
			WriteName("MOVEM", size);
			if(toMemory) {
				WriteRegisterList(mask, (operand >> 3) == 4);
				_text.Write(',');
				WriteOperand(operand, size, ControlAlterable | PreDecrementBit);
			} else {
				WriteOperand(operand, size, Control | PostIncrementBit);
				_text.Write(',');
				WriteRegisterList(mask, false);
			}
		}

		void DecodeControl(uint16_t opCode)
		{
			static constexpr const char* names[8] = { "RESET", "NOP", "STOP", "RTE", "", "RTS", "TRAPV", "RTR" };
			uint8_t reg = opCode & 7;
			switch((opCode >> 3) & 7) {
				case 0:
				case 1: _text.WriteAll("TRAP #", std::to_string(opCode & 0x0F)); break;

				case 2:
					_text.WriteAll("LINK ", AddressRegs[reg], ",#");
					WriteSigned((int16_t)ReadWord());
					break;

				case 3: _text.WriteAll("UNLK ", AddressRegs[reg]); break;
				case 4: _text.WriteAll("MOVE ", AddressRegs[reg], ",USP"); break;
				case 5: _text.WriteAll("MOVE USP,", AddressRegs[reg]); break;

				case 6:
					if(reg == 2) {
						WriteName("STOP");
						WriteImmediate(2);
					} else if(reg == 4) {
						_isIllegal = true;
					} else {
						_text.Write(names[reg]);
					}
					break;

				default: _isIllegal = true; break;
			}
		}

		void DecodeQuick(uint16_t opCode)
		{
			uint8_t type = (opCode >> 6) & 3;
			if(type < 3) {
				uint8_t value = (opCode >> 9) & 7;
				WriteName((opCode & 0x0100) ? "SUBQ" : "ADDQ", 1 << type);
				_text.WriteAll('#', (char)('0' + (value ? value : 8)), ',');
				WriteOperand(opCode & 0x3F, 1 << type, Alterable);
			} else if((opCode & 0x38) == 0x08) {
				_text.WriteAll("DB", Conditions[(opCode >> 8) & 0x0F], ' ', DataRegs[opCode & 7], ',');
				uint32_t pc = GetPc();
				WriteAddress(pc + (int16_t)ReadWord());
			} else {
				_text.WriteAll('S', Conditions[(opCode >> 8) & 0x0F], ' ');
				WriteOperand(opCode & 0x3F, 1, DataAlterable);
			}
		}

		void DecodeBranch(uint16_t opCode)
		{
			uint8_t condition = (opCode >> 8) & 0x0F;
			_text.WriteAll('B', condition == 0 ? "RA" : (condition == 1 ? "SR" : Conditions[condition]));
			uint32_t pc = GetPc();
			int8_t displacement = (int8_t)opCode;
			_text.Write(displacement ? ".S " : ".W ");
			WriteAddress(pc + (displacement ? displacement : (int16_t)ReadWord()));
		}

		void DecodeOrDivide(uint16_t opCode)
		{
			if((opCode & 0xC0) == 0xC0) {
				WriteName((opCode & 0x0100) ? "DIVS" : "DIVU", 2);
				WriteOperand(opCode & 0x3F, 2, DataOperand);
				_text.WriteAll(',', DataRegs[(opCode >> 9) & 7]);
			} else if((opCode & 0x01F0) == 0x0100) {
				WriteExtended("SBCD", 1, opCode);
			} else {
				WriteArithmetic("OR", opCode, DataOperand);
			}
		}

		void DecodeAddSubtract(uint16_t opCode, bool isAdd)
		{
			uint8_t type = (opCode >> 6) & 3;
			if(type == 3) {
				uint8_t size = (opCode & 0x0100) ? 4 : 2;
				WriteName(isAdd ? "ADDA" : "SUBA", size);
				WriteOperand(opCode & 0x3F, size, AnyOperand);
				_text.WriteAll(',', AddressRegs[(opCode >> 9) & 7]);
			} else if((opCode & 0x0130) == 0x0100) {
				WriteExtended(isAdd ? "ADDX" : "SUBX", 1 << type, opCode);
			} else {
				WriteArithmetic(isAdd ? "ADD" : "SUB", opCode, AnyOperand);
			}
		}

		void DecodeCompare(uint16_t opCode)
		{
			uint8_t type = (opCode >> 6) & 3;
			uint8_t reg = (opCode >> 9) & 7;
			if(type == 3) {
				uint8_t size = (opCode & 0x0100) ? 4 : 2;
				WriteName("CMPA", size);
				WriteOperand(opCode & 0x3F, size, AnyOperand);
				_text.WriteAll(',', AddressRegs[reg]);
			} else if(!(opCode & 0x0100)) {
				WriteArithmetic("CMP", opCode, AnyOperand);
			} else if((opCode & 0x38) == 0x08) {
				WriteName("CMPM", 1 << type);
				WriteOperand(0x18 | (opCode & 7), 1 << type, AnyOperand);
				_text.Write(',');
				WriteOperand(0x18 | reg, 1 << type, AnyOperand);
			} else {
				WriteName("EOR", 1 << type);
				_text.WriteAll(DataRegs[reg], ',');
				WriteOperand(opCode & 0x3F, 1 << type, DataAlterable);
			}
		}

		void DecodeAndMultiply(uint16_t opCode)
		{
			uint8_t x = (opCode >> 9) & 7;
			uint8_t y = opCode & 7;
			if((opCode & 0xC0) == 0xC0) {
				WriteName((opCode & 0x0100) ? "MULS" : "MULU", 2);
				WriteOperand(opCode & 0x3F, 2, DataOperand);
				_text.WriteAll(',', DataRegs[x]);
			} else if((opCode & 0x01F0) == 0x0100) {
				WriteExtended("ABCD", 1, opCode);
			} else if((opCode & 0x01F8) == 0x0140) {
				_text.WriteAll("EXG ", DataRegs[x], ',', DataRegs[y]);
			} else if((opCode & 0x01F8) == 0x0148) {
				_text.WriteAll("EXG ", AddressRegs[x], ',', AddressRegs[y]);
			} else if((opCode & 0x01F8) == 0x0188) {
				_text.WriteAll("EXG ", DataRegs[x], ',', AddressRegs[y]);
			} else {
				WriteArithmetic("AND", opCode, DataOperand);
			}
		}

		void DecodeShift(uint16_t opCode)
		{
			static constexpr const char* names[4] = { "AS", "LS", "ROX", "RO" };
			char direction = (opCode & 0x0100) ? 'L' : 'R';
			uint8_t type = (opCode >> 6) & 3;
			if(type == 3) {
				if(opCode & 0x0800) {
					_isIllegal = true;
					return;
				}
				_text.WriteAll(names[(opCode >> 9) & 3], direction, ".W ");
				WriteOperand(opCode & 0x3F, 2, MemoryAlterable);
			} else {
				uint8_t count = (opCode >> 9) & 7;
				_text.WriteAll(names[(opCode >> 3) & 3], direction, type == 0 ? ".B " : (type == 1 ? ".W " : ".L "));
				if(opCode & 0x20) {
					_text.Write(DataRegs[count]);
				} else {
					_text.WriteAll('#', (char)('0' + (count ? count : 8)));
				}
				_text.WriteAll(',', DataRegs[opCode & 7]);
			}
		}

		void Decode()
		{
			uint16_t opCode = _words[0];
			switch(opCode >> 12) {
				case 0x0: DecodeBitsAndImmediates(opCode); break;
				case 0x1: DecodeMove(opCode, 1); break;
				case 0x2: DecodeMove(opCode, 4); break;
				case 0x3: DecodeMove(opCode, 2); break;
				case 0x4: DecodeMiscellaneous(opCode); break;
				case 0x5: DecodeQuick(opCode); break;
				case 0x6: DecodeBranch(opCode); break;

				case 0x7:
					if(opCode & 0x0100) {
						_isIllegal = true;
					} else {
						_text.WriteAll("MOVEQ #$", HexUtilities::ToHex((uint8_t)opCode), ',', DataRegs[(opCode >> 9) & 7]);
					}
					break;

				case 0x8: DecodeOrDivide(opCode); break;
				case 0x9: DecodeAddSubtract(opCode, false); break;
				case 0xB: DecodeCompare(opCode); break;
				case 0xC: DecodeAndMultiply(opCode); break;
				case 0xD: DecodeAddSubtract(opCode, true); break;
				case 0xE: DecodeShift(opCode); break;

				case 0xA: _text.WriteAll("LINEA $", HexUtilities::ToHex(opCode).substr(1)); break;
				case 0xF: _text.WriteAll("LINEF $", HexUtilities::ToHex(opCode).substr(1)); break;
			}

			if(_isIllegal) {
				_text.Reset();
				_text.WriteAll("ILLEGAL $", HexUtilities::ToHex(opCode));
				_wordCount = 1;
				_hasMemory = false;
			}
		}

	public:
		M68kInstruction(uint16_t opCode)
		{
			_words[0] = opCode;
			Decode();
		}

		M68kInstruction(DisassemblyInfo& info, uint32_t address, LabelManager* labels, bool useLowerCase) : _text(useLowerCase)
		{
			_address = address;
			_labels = labels;
			_memType = DebugUtilities::GetCpuMemoryType(info.GetCpuType());
			uint8_t* bytes = info.GetByteCode();
			for(int i = 0; i < info.GetOpSize() / 2; i++) {
				_words[i] = (bytes[i * 2] << 8) | bytes[i * 2 + 1];
			}
			Decode();
		}

		uint8_t GetSize() { return _wordCount * 2; }
		const char* GetText() { return _text.ToString(); }

		EffectiveAddressInfo GetEffectiveAddress(MdM68kState& state)
		{
			if(!_hasMemory) {
				return {};
			}

			auto getIndex = [&]() {
				uint16_t extension = (uint16_t)_memory.Value;
				uint32_t value = (extension & 0x8000) ? state.A[(extension >> 12) & 7] : state.D[(extension >> 12) & 7];
				return ((extension & 0x0800) ? value : (uint32_t)(int16_t)value) + (int8_t)extension;
			};

			uint32_t address = state.A[_memory.Reg];
			bool isInText = false;
			switch(_memory.Type) {
				case Mode::PreDecrement: address -= _memory.Size == 1 && _memory.Reg == 7 ? 2 : _memory.Size; break;
				case Mode::Displacement: address += _memory.Value; break;
				case Mode::Index: address += getIndex(); break;
				case Mode::PcIndex: address = _memory.Pc + getIndex(); break;

				case Mode::AbsoluteShort:
				case Mode::AbsoluteLong:
					address = _memory.Value;
					isInText = true;
					break;

				case Mode::PcDisplacement:
					address = _memory.Pc + _memory.Value;
					isInText = true;
					break;

				default: break;
			}
			return EffectiveAddressInfo(address & 0xFFFFFF, _memory.Size, !isInText);
		}
	};

	struct OpSizeTable
	{
		uint8_t Sizes[0x10000];

		OpSizeTable()
		{
			for(uint32_t i = 0; i < 0x10000; i++) {
				Sizes[i] = M68kInstruction((uint16_t)i).GetSize();
			}
		}
	};
}

void MdDisUtils::GetDisassembly(DisassemblyInfo& info, string& out, uint32_t memoryAddr, LabelManager* labelManager, EmuSettings* settings)
{
	out += M68kInstruction(info, memoryAddr, labelManager, settings->GetDebugConfig().UseLowerCaseDisassembly).GetText();
}

//state.PC: address of the instruction
EffectiveAddressInfo MdDisUtils::GetEffectiveAddress(DisassemblyInfo& info, MdM68kState& state)
{
	return M68kInstruction(info, state.PC, nullptr, false).GetEffectiveAddress(state);
}

uint8_t MdDisUtils::GetOpSize(uint16_t opCode)
{
	//The size only depends on the first word
	static const OpSizeTable table;
	return table.Sizes[opCode];
}

uint8_t MdDisUtils::GetOpSize(uint32_t cpuAddress, MemoryType memType, MemoryDumper* memoryDumper)
{
	return GetOpSize((uint16_t)((memoryDumper->GetMemoryValue(memType, cpuAddress) << 8) | memoryDumper->GetMemoryValue(memType, cpuAddress + 1)));
}

bool MdDisUtils::IsJumpToSub(uint16_t opCode)
{
	return (opCode & 0xFFC0) == 0x4E80 || (opCode & 0xFF00) == 0x6100 || (opCode & 0xFFF0) == 0x4E40; //JSR, BSR, TRAP
}

bool MdDisUtils::IsReturnInstruction(uint16_t opCode)
{
	return opCode == 0x4E75 || opCode == 0x4E73 || opCode == 0x4E77; //RTS, RTE, RTR
}

bool MdDisUtils::IsUnconditionalJump(uint16_t opCode)
{
	return (opCode & 0xFFC0) == 0x4EC0 || (opCode & 0xFF00) == 0x6000; //JMP, BRA
}

bool MdDisUtils::IsConditionalJump(uint16_t opCode)
{
	return ((opCode & 0xF000) == 0x6000 && (opCode & 0x0F00) >= 0x0200) || (opCode & 0xF0F8) == 0x50C8; //Bcc, DBcc
}

CdlFlags::CdlFlags MdDisUtils::GetOpFlags(uint16_t opCode, uint32_t pc, uint32_t prevPc, uint8_t prevOpSize)
{
	if(pc != prevPc + prevOpSize) {
		if(IsJumpToSub(opCode)) {
			return CdlFlags::SubEntryPoint;
		} else if(IsUnconditionalJump(opCode) || IsConditionalJump(opCode)) {
			return CdlFlags::JumpTarget;
		}
	}
	return CdlFlags::None;
}
