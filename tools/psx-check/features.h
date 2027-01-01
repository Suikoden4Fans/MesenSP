//Included by check.cpp

class FeatureChecks final
{
private:
	int _failures = 0;
	fs::path _folder;
	fs::path _home;
	TestKeyManager _keys;

	void Check(string name, bool passed)
	{
		std::cout << (passed ? "ok   " : "FAIL ") << name << std::endl;
		_failures += passed ? 0 : 1;
	}

	bool LoadProgram(TestConsole& test, string program, bool startThread = false)
	{
		bool loaded = test.Load(_folder / (program == "disc" ? "disc.cue" : program + ".exe"), startThread);
		if(!loaded) {
			Check(program + ": not loaded", false);
		}
		return loaded;
	}

	//What the program has received from a controller (see test_input in tests/PSX/src/main.c)
	static uint8_t GetPadType(TestConsole& test, int port) { return (uint8_t)test.GetResult(2 + port * 8); }
	static uint16_t GetPadButtons(TestConsole& test, int port) { return (uint16_t)~(test.GetResult(3 + port * 8) | (test.GetResult(4 + port * 8) << 8)); }
	static uint8_t GetPadByte(TestConsole& test, int port, int index) { return (uint8_t)test.GetResult(5 + port * 8 + index); }

	//Bits of the 2 bytes that a controller sends
	static constexpr uint16_t ButtonBits[16] = { 0x0010, 0x0040, 0x0080, 0x0020, 0x0008, 0x0001, 0x4000, 0x2000, 0x8000, 0x1000, 0x0400, 0x0800, 0x0100, 0x0200, 0x0002, 0x0004 };

	void CheckButtons()
	{
		for(ControllerType type : { ControllerType::PsxController, ControllerType::PsxDualShock }) {
			bool isDualShock = type == ControllerType::PsxDualShock;
			TestConsole test;
			test.GetConfig().Port1.Type = type;
			test.GetConfig().Port2.Type = type;
			if(!LoadProgram(test, "input")) {
				return;
			}

			TestInput input;
			test.Emu.RegisterInputProvider(&input);
			test.Run(30);

			bool ok = true;
			for(int port = 0; port < 2; port++) {
				ok &= GetPadType(test, port) == 0x41 && GetPadButtons(test, port) == 0;
				for(int button = 0; button < 16; button++) {
					input.Buttons[port] = 1 << button;
					test.Run();
					//The digital controller has no sticks: no L3 and R3. The DualShock only sends them when the sticks are on.
					uint16_t expected = button == PsxController::L3 || button == PsxController::R3 ? 0 : ButtonBits[button];
					if(GetPadButtons(test, port) != expected || GetPadButtons(test, 1 - port) != 0) {
						std::cout << "  port " << (port + 1) << ", button " << button << ": " << HexUtilities::ToHex(GetPadButtons(test, port)) << ", other port: " << HexUtilities::ToHex(GetPadButtons(test, 1 - port)) << "\n";
						ok = false;
					}
				}
				input.Buttons[port] = 0;
				test.Run();
			}
			Check(string("buttons: ") + (isDualShock ? "DualShock without sticks" : "digital controller"), ok);

			//Nothing connected
			test.GetConfig().Port2.Type = ControllerType::None;
			test.Run(5);
			ok = GetPadType(test, 0) == 0x41 && test.GetResult(9) == 0;
			test.GetConfig().Port2.Type = type;
			test.Run(5);
			ok &= GetPadType(test, 1) == 0x41 && test.GetResult(9) > 1;
			Check(string("controller connected and disconnected: ") + (isDualShock ? "DualShock" : "digital controller"), ok);
			test.Emu.UnregisterInputProvider(&input);
		}
	}

	void CheckSticks()
	{
		TestConsole test;
		if(!LoadProgram(test, "input")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(30);

		//The "Analog" button turns the sticks on and off
		auto pressAnalog = [&](int port) {
			input.Buttons[port] = 1 << PsxController::Analog;
			test.Run(4);
			input.Buttons[port] = 0;
			test.Run(4);
		};
		bool ok = true;
		for(int port = 0; port < 2; port++) {
			ok &= GetPadType(test, port) == 0x41;
			pressAnalog(port);
			ok &= GetPadType(test, port) == 0x73;

			//The bytes are those of the right stick, then the left one: X, Y
			static constexpr int order[4] = { PsxController::RightX, PsxController::RightY, PsxController::LeftX, PsxController::LeftY };
			static constexpr std::pair<int, uint8_t> positions[] = { { 0, 0x80 }, { -127, 0x00 }, { 127, 0xFF }, { 64, 0xC0 }, { -64, 0x40 }, { 1, 0x81 }, { 0, 0x80 } };
			for(int i = 0; i < 4; i++) {
				for(auto [value, expected] : positions) {
					input.Analog[port][order[i]] = value;
					test.Run();
					for(int j = 0; j < 4; j++) {
						uint8_t position = GetPadByte(test, port, j);
						if(position != (i == j ? expected : 0x80)) {
							std::cout << "  port " << (port + 1) << ", stick " << i << ", value " << value << ": byte " << j << " is " << HexUtilities::ToHex(position) << "\n";
							ok = false;
						}
					}
				}
			}
			for(int button = 0; button < 16; button++) {
				input.Buttons[port] = 1 << button;
				test.Run();
				ok &= GetPadButtons(test, port) == ButtonBits[button];
			}
			input.Buttons[port] = 0;
			pressAnalog(port);
			ok &= GetPadType(test, port) == 0x41;
		}
		Check("DualShock: sticks", ok);

		//Vibration: the small motor is on or off, the big one has a speed
		ok = _keys.Vibration[0] == 0 && _keys.Vibration[1] == 0;
		test.SetResult(17, 0x8001);
		test.Run(5);
		ok &= _keys.Vibration[0] == 0xFFFF && std::abs(_keys.Vibration[1] - 0x8080) < 0x200;
		test.SetResult(17, 0xFF00);
		test.Run(5);
		ok &= _keys.Vibration[0] == 0 && _keys.Vibration[1] == 0xFFFF;
		test.GetConfig().Vibration = false;
		test.Run(5);
		ok &= _keys.Vibration[0] == 0 && _keys.Vibration[1] == 0;
		test.GetConfig().Vibration = true;
		test.Run(5);
		ok &= _keys.Vibration[1] == 0xFFFF;
		test.SetResult(17, 0);
		test.Run(5);
		ok &= _keys.Vibration[0] == 0 && _keys.Vibration[1] == 0;
		if(!ok) {
			std::cout << "  motors: " << _keys.Vibration[0] << ", " << _keys.Vibration[1] << "\n";
		}
		Check("DualShock: vibration", ok);

		//The text of the movies has everything
		std::shared_ptr<BaseControlDevice> device = test.Console->GetControlManager()->GetControlDevice(0);
		PsxController* controller = (PsxController*)device.get();
		controller->SetAnalogValue(PsxController::LeftX, -100);
		controller->SetAnalogValue(PsxController::RightY, 55);
		controller->SetBit(PsxController::Cross);
		controller->SetBit(PsxController::R3);
		controller->SetBit(PsxController::Analog);
		string text = controller->GetTextState();
		controller->SetTextState("0 0 0 0 .................");
		ok = controller->GetAnalogValue(PsxController::LeftX) == 0 && !controller->IsPressed(PsxController::Cross);
		controller->SetTextState(text);
		ok &= controller->GetAnalogValue(PsxController::LeftX) == -100 && controller->GetAnalogValue(PsxController::RightY) == 55 && controller->GetAnalogValue(PsxController::LeftY) == 0;
		ok &= controller->IsPressed(PsxController::Cross) && controller->IsPressed(PsxController::R3) && controller->IsPressed(PsxController::Analog) && !controller->IsPressed(PsxController::Circle);
		ok &= controller->GetTextState() == text;
		Check("DualShock: text of the movies", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	void CheckKeys()
	{
		TestConsole test;
		KeyMapping& mapping = test.GetConfig().Port1.Keys.Mapping1;
		mapping.Up = 1;
		mapping.Down = 2;
		mapping.Left = 3;
		mapping.Right = 4;
		mapping.Start = 5;
		mapping.Select = 6;
		mapping.A = 7;
		mapping.B = 8;
		mapping.X = 9;
		mapping.Y = 10;
		mapping.L = 11;
		mapping.R = 12;
		for(uint16_t i = 0; i < PsxController::CustomKeyCount; i++) {
			mapping.CustomKeys[i] = 13 + i;
		}
		mapping.TurboA = 40;
		test.GetConfig().Port1.Keys.TurboSpeed = 2;
		if(!LoadProgram(test, "input")) {
			return;
		}
		test.Run(30);

		auto getPad = [&](std::set<uint16_t> keys) {
			_keys.PressedKeys = keys;
			test.Run();
			return GetPadButtons(test, 0);
		};
		bool ok = getPad({}) == 0;
		for(uint16_t key = 1; key <= 14; key++) {
			ok &= getPad({ key }) == ButtonBits[key - 1];
		}

		//Opposite directions are ignored
		ok &= getPad({ 1, 2, 7 }) == 0x4000 && getPad({ 3, 4, 7 }) == 0x4000 && getPad({ 1, 2, 3 }) == 0x0080;

		//The sticks, when they are on
		getPad({ 13 + PsxController::KeyAnalog });
		getPad({});
		ok &= GetPadType(test, 0) == 0x73;
		ok &= getPad({ 13 + PsxController::KeyL3 }) == 0x0002 && getPad({ 13 + PsxController::KeyR3 }) == 0x0004;
		static constexpr uint8_t expected[8][4] = {
			{ 0x80, 0x80, 0x80, 0x00 }, { 0x80, 0x80, 0x80, 0xFF }, { 0x80, 0x80, 0x00, 0x80 }, { 0x80, 0x80, 0xFF, 0x80 }, { 0x80, 0x00, 0x80, 0x80 }, { 0x80, 0xFF, 0x80, 0x80 }, { 0x00, 0x80, 0x80, 0x80 }, { 0xFF, 0x80, 0x80, 0x80 }
		};
		for(int i = 0; i < 8; i++) {
			getPad({ (uint16_t)(13 + PsxController::KeySticks + i) });
			for(int j = 0; j < 4; j++) {
				ok &= GetPadByte(test, 0, j) == expected[i][j];
			}
		}

		//Turbo: pressed and released, again and again
		std::set<bool> states;
		_keys.PressedKeys = { 40 };
		for(int i = 0; i < 20; i++) {
			test.Run(1);
			states.insert((GetPadButtons(test, 0) & 0x4000) != 0);
		}
		ok &= states.size() == 2;
		_keys.PressedKeys.clear();
		Check("keyboard", ok);
	}

	void CheckMouse()
	{
		TestConsole test;
		test.GetConfig().Port1.Type = ControllerType::PsxMouse;
		if(!LoadProgram(test, "input")) {
			return;
		}

		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(30);
		bool ok = GetPadType(test, 0) == 0x12;

		//The movement that the console reads is the sum of all of those since the last time (at most 127 each time)
		auto move = [&](int16_t dx, int16_t dy) {
			input.Movement = { dx, dy };
			int x = 0;
			int y = 0;
			for(int i = 0; i < 8; i++) {
				test.Run(1);
				input.Movement = {};
				x += (int8_t)GetPadByte(test, 0, 0);
				y += (int8_t)GetPadByte(test, 0, 1);
			}
			if(x != dx || y != dy) {
				std::cout << "  mouse: " << dx << "," << dy << " -> " << x << "," << y << "\n";
			}
			return x == dx && y == dy;
		};
		ok &= move(10, 0) && move(0, 20) && move(-100, -50) && move(120, 100) && move(0, 0) && move(-1, 1);

		input.Buttons[0] = 1 << PsxMouse::Left;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0x0B00;
		input.Buttons[0] = 1 << PsxMouse::Right;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0x0700;
		input.Buttons[0] = 0;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0x0300;
		if(!ok) {
			std::cout << "  type " << (int)GetPadType(test, 0) << ", buttons " << HexUtilities::ToHex(GetPadButtons(test, 0)) << "\n";
		}
		Check("mouse", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	void CheckNeGcon()
	{
		TestConsole test;
		test.GetConfig().Port1.Type = ControllerType::PsxNeGcon;
		if(!LoadProgram(test, "input")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(30);
		bool ok = GetPadType(test, 0) == 0x23 && GetPadButtons(test, 0) == 0;
		for(auto [value, expected] : { std::pair<int, int> { 0, 0x80 }, { -127, 0 }, { 127, 0xFF }, { 50, 0xB2 } }) {
			input.Analog[0][0] = value;
			test.Run();
			ok &= GetPadByte(test, 0, 0) == expected;
		}
		for(int i = 1; i < 4; i++) {
			for(int value : { 0, 1, 100, 255, 0 }) {
				input.Analog[0][i] = value;
				test.Run();
				for(int j = 1; j < 4; j++) {
					ok &= GetPadByte(test, 0, j) == (i == j ? value : 0);
				}
			}
		}
		static constexpr std::pair<int, uint16_t> buttons[] = {
			{ PsxController::Up, 0x0010 }, { PsxController::Down, 0x0040 }, { PsxController::Left, 0x0080 }, { PsxController::Right, 0x0020 }, { PsxController::Start, 0x0008 }, { PsxController::Circle, 0x2000 }, { PsxController::Triangle, 0x1000 }, { PsxController::R1, 0x0800 }
		};
		for(auto [button, expected] : buttons) {
			input.Buttons[0] = 1 << button;
			test.Run();
			ok &= GetPadButtons(test, 0) == expected;
		}
		Check("neGcon", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	void CheckLightGuns()
	{
		for(ControllerType type : { ControllerType::PsxGunCon, ControllerType::PsxJustifier }) {
			bool isGunCon = type == ControllerType::PsxGunCon;
			for(int port = 0; port < 2; port++) {
				TestConsole test;
				(port == 0 ? test.GetConfig().Port1 : test.GetConfig().Port2).Type = type;
				(port == 0 ? test.GetConfig().Port2 : test.GetConfig().Port1).Type = ControllerType::PsxController;
				if(!LoadProgram(test, "input")) {
					return;
				}

				TestInput input;
				test.Emu.RegisterInputProvider(&input);
				input.Position = { 160, 120 };
				test.Run(30);
				test.SetResult(17, 0x10);
				test.Run(5);
				bool ok = GetPadType(test, port) == (isGunCon ? 0x63 : 0x31) && GetPadButtons(test, port) == 0;

				//GunCon: position in units of its own clock (8 MHz), and the line. Justifier: the console's timers (see test_input)
				double scale = isGunCon ? 8 * 8.0 / 53.693 : 1;
				double firstX = 0;
				int firstY = 0;
				for(int y : { 8, 50, 100, 150, 230 }) {
					for(int x : { 8, 80, 160, 240, 311 }) {
						input.Position = { (int16_t)x, (int16_t)y };
						test.Run(4);
						int posX = isGunCon ? GetPadByte(test, port, 0) | (GetPadByte(test, port, 1) << 8) : (int)test.GetResult(26);
						int posY = isGunCon ? GetPadByte(test, port, 2) | (GetPadByte(test, port, 3) << 8) : (int)test.GetResult(25);
						if(firstY == 0) {
							firstX = posX - x * scale;
							firstY = posY - y;
						}
						bool isSeen = isGunCon || test.GetResult(24) == 1;
						if(!isSeen || std::abs(posX - x * scale - firstX) > (isGunCon ? 2 : 12) || std::abs(posY - y - firstY) > 1) {
							std::cout << "  gun at " << x << "," << y << ": " << posX << "," << posY << (isSeen ? "" : " (no light)") << "\n";
							ok = false;
						}
					}
				}
				ok &= firstX > 0 && firstX < (isGunCon ? 0x80 : 300) && firstY > 0 && firstY < 40;

				//Trigger and the 2 other buttons
				input.Position = { 160, 120 };
				static constexpr std::pair<int, std::pair<uint16_t, uint16_t>> buttons[] = {
					{ PsxLightGun::Trigger, { 0x2000, 0x8000 } }, { PsxLightGun::A, { 0x0008, 0x4000 } }, { PsxLightGun::B, { 0x4000, 0x0008 } }
				};
				for(auto [button, bits] : buttons) {
					input.Buttons[port] = 1 << button;
					test.Run(4);
					uint16_t expected = isGunCon ? bits.first : bits.second;
					if(GetPadButtons(test, port) != expected) {
						std::cout << "  button " << button << ": " << HexUtilities::ToHex(GetPadButtons(test, port)) << "\n";
						ok = false;
					}
				}
				input.Buttons[port] = 0;
				test.Run(4);
				ok &= GetPadButtons(test, port) == 0;

				//A shot outside of the picture, with the mouse or with the key for this: the trigger is seen, but not the light
				auto isReloaded = [&]() {
					bool hasShot = false;
					bool hasNoLight = false;
					for(int i = 0; i < 30; i++) {
						test.Run(1);
						hasShot |= GetPadButtons(test, port) == (isGunCon ? 0x2000 : 0x8000);
						int posX = GetPadByte(test, port, 0) | (GetPadByte(test, port, 1) << 8);
						hasNoLight |= isGunCon ? posX == 1 : test.GetResult(24) == 0;
					}
					return hasShot && hasNoLight;
				};
				input.Buttons[port] = 1 << PsxLightGun::Reload;
				bool isOk = isReloaded();
				input.Buttons[port] = 0;
				test.Run(30);
				input.Position = { -1, -1 };
				input.Buttons[port] = 1 << PsxLightGun::Trigger;
				isOk &= isReloaded();
				if(!isOk) {
					std::cout << "  no shot outside of the picture\n";
				}
				Check(string(isGunCon ? "GunCon" : "Justifier") + ", port " + (port == 0 ? "1" : "2"), ok && isOk);
				test.Emu.UnregisterInputProvider(&input);
			}
		}
	}

	static bool SetCheats(TestConsole& test, vector<string> lines)
	{
		vector<CheatCode> codes;
		for(string line : lines) {
			line.erase(std::remove(line.begin(), line.end(), ' '), line.end());
			CheatCode code = {};
			code.Type = CheatType::PsxGameShark;
			memcpy(code.Code, line.c_str(), std::min(line.size(), sizeof(code.Code) - 1));
			InternalCheatCode converted = {};
			if(!test.Emu.GetCheatManager()->GetConvertedCheat(code, converted)) {
				return false;
			}
			codes.push_back(code);
		}
		test.Emu.GetCheatManager()->SetCheats(codes);
		test.Console->ProcessNotification(ConsoleNotificationType::CheatsChanged, nullptr);
		return true;
	}

	void CheckCheats()
	{
		TestConsole test;
		if(!LoadProgram(test, "memory")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(40);

		//The program copies what the processor reads at $80140000 to results 1 and 2, and at $1F800000 to results 3 and 4
		auto check = [&](const char* name, uint32_t first, uint32_t second) {
			test.Run();
			bool isOk = test.GetResult(1) == first && test.GetResult(2) == second;
			if(!isOk) {
				std::cout << "  " << name << ": " << HexUtilities::ToHex32(test.GetResult(1)) << " " << HexUtilities::ToHex32(test.GetResult(2)) << "\n";
			}
			return isOk;
		};
		auto reset = [&]() {
			SetCheats(test, {});
			static constexpr uint8_t values[8] = { 0x44, 0x33, 0x22, 0x11, 0x88, 0x77, 0x66, 0x55 };
			for(int i = 0; i < 8; i++) {
				test.WriteRaw(MemoryType::PsxWorkRam, 0x140000 + i, values[i]);
			}
			test.Run();
		};
		bool ok = check("start", 0x11223344, 0x55667788);
		ok &= SetCheats(test, { "80140000 ABCD", "30140003 00EF" }) && check("80, 30", 0xEF22ABCD, 0x55667788);

		//Conditions: the next code is only used when the memory has this value
		reset();
		ok &= SetCheats(test, { "D0140000 3344", "80140004 0001", "D0140000 3345", "80140006 0002" }) && check("D0", 0x11223344, 0x55660001);
		reset();
		ok &= SetCheats(test, { "D1140000 3344", "80140004 0001", "D1140000 3345", "80140006 0002" }) && check("D1", 0x11223344, 0x00027788);
		reset();
		ok &= SetCheats(test, { "D2140000 3345", "80140004 0001", "D2140000 3344", "80140006 0002" }) && check("D2", 0x11223344, 0x55660001);
		reset();
		ok &= SetCheats(test, { "D3140000 3343", "80140004 0001", "D3140000 3344", "80140006 0002" }) && check("D3", 0x11223344, 0x55660001);
		reset();
		ok &= SetCheats(test, { "E0140000 0044", "80140004 0001", "E0140001 0044", "80140006 0002" }) && check("E0", 0x11223344, 0x55660001);

		//Several conditions
		reset();
		ok &= SetCheats(test, { "D0140000 3344", "D0140002 1122", "80140004 0001", "D0140000 0000", "D0140002 1122", "80140006 0002" }) && check("2 conditions", 0x11223344, 0x55660001);

		//Several addresses: 4 times, 2 bytes further, the value + 1
		reset();
		ok &= SetCheats(test, { "50000402 0001", "80140000 0010" }) && check("50", 0x00110010, 0x00130012);

		//Scratchpad
		ok &= SetCheats(test, { "1F800000 1234" });
		test.Run();
		ok &= test.GetResult(3) == 0xAABB1234 && test.GetResult(4) == 0x01020304;

		//The value changes at each frame
		reset();
		ok &= SetCheats(test, { "10140000 0001", "21140004 0001" });
		test.Run(4);
		uint32_t first = test.GetResult(1) - 0x11223344;
		uint32_t second = (0x55667788 - test.GetResult(2)) & 0xFF;
		ok &= first >= 3 && first <= 5 && second >= 3 && second <= 5;

		//While buttons are pressed (cross: $0040, start: $0800)
		reset();
		ok &= SetCheats(test, { "D4000000 0840", "80140000 7777" }) && check("D4, nothing pressed", 0x11223344, 0x55667788);
		input.Buttons[0] = (1 << PsxController::Cross) | (1 << PsxController::Start);
		ok &= check("D4, pressed", 0x11227777, 0x55667788);
		input.Buttons[0] = 0;

		//Turned off
		reset();
		ok &= check("no cheats", 0x11223344, 0x55667788);

		//Not a code
		for(string line : { "80140000", "80140000 ABC", "8014000G ABCD", "80140000 ABCDE", "" }) {
			ok &= !SetCheats(test, { line });
		}
		Check("cheats (GameShark)", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	//See GetFreezeId in UI/Interop/MemoryTypeExtensions.cs
	static uint32_t GetUiAddress(MemoryType type, uint32_t offset)
	{
		switch(type) {
			case MemoryType::PsxWorkRam: return 0xD0000000 | offset;
			case MemoryType::PsxScratchpad: return 0xD1000000 | offset;
			case MemoryType::PsxVideoRam: return 0xD2000000 | offset;
			case MemoryType::PsxSoundRam: return 0xD3000000 | offset;
			case MemoryType::PsxMemoryCard1: return 0xD4000000 | offset;
			default: return 0xD5000000 | offset;
		}
	}

	void CheckFrozenMemory()
	{
		struct Block
		{
			const char* Name;
			MemoryType Type;
			uint32_t Offset;
			vector<uint32_t> Starts; //Parts that the program changes, 32 bytes each
			int64_t Address; //The same memory in the processor's memory, or -1
			int Result; //Result with the first 4 bytes, as the processor reads them, or -1
		};

		//The program always writes to these places, with all the types of writes
		const Block blocks[] = {
			{ "work RAM, written by the processor", MemoryType::PsxWorkRam, 0x140000, { 0x00, 0x20, 0x40, 0x60 }, 0x140000, 16 },
			{ "work RAM, other addresses of the processor", MemoryType::PsxWorkRam, 0x140080, { 0x00, 0x20, 0x40 }, 0x140080, 20 },
			{ "work RAM, DMA from the video chip", MemoryType::PsxWorkRam, 0x140100, { 0x00, 0x20, 0x40, 0x60 }, 0x140100, 24 },
			{ "scratchpad", MemoryType::PsxScratchpad, 0x100, { 0x00, 0x20, 0x40, 0x60 }, DebugUtilities::PsxHardwarePosition + 0x100, 32 },
			{ "video RAM, data of the processor", MemoryType::PsxVideoRam, (256 * 1024 + 512) * 2, { 0x00 }, -1, -1 },
			{ "video RAM, filled", MemoryType::PsxVideoRam, (257 * 1024 + 512) * 2, { 0x00 }, -1, -1 },
			{ "video RAM, copied", MemoryType::PsxVideoRam, (258 * 1024 + 512) * 2, { 0x00 }, -1, -1 },
			{ "video RAM, drawn", MemoryType::PsxVideoRam, (259 * 1024 + 512) * 2, { 0x00 }, -1, -1 },
			{ "video RAM, DMA", MemoryType::PsxVideoRam, (400 * 1024 + 512) * 2, { 0x00 }, -1, -1 },
			{ "sound RAM, data of the processor", MemoryType::PsxSoundRam, 0x4000, { 0x00, 0x20 }, -1, -1 },
			{ "sound RAM, DMA", MemoryType::PsxSoundRam, 0x4040, { 0x00, 0x20 }, -1, -1 },
		};

		TestConsole test;
		if(!LoadProgram(test, "writes")) {
			return;
		}
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		IDebugger* cpu = debugger->GetCpuDebugger(CpuType::Psx);
		test.Run(20);

		for(const Block& block : blocks) {
			bool ok = true;
			auto read = [&](uint32_t offset) { return test.Read8(block.Type, block.Offset + offset); };
			auto isFrozen = [&](uint32_t address) {
				bool frozen = false;
				cpu->GetFrozenState(address, address, &frozen);
				return frozen;
			};

			//Every byte of the first block. For the others, less bytes, but still all the positions in a value of 32 bits.
			uint32_t step = &block == blocks ? 1 : 3;
			for(uint32_t start : block.Starts) {
				for(uint32_t i = start; i < start + 32; i += step) {
					uint32_t uiAddress = GetUiAddress(block.Type, block.Offset + i);
					uint32_t address = (i & 1) && block.Address >= 0 ? (uint32_t)block.Address + i : uiAddress;

					uint8_t value = 0x80 + i;
					memory->SetMemoryValue(block.Type, block.Offset + i, value);
					cpu->UpdateFrozenAddresses(address, address, true);
					bool isOk = isFrozen(address) && isFrozen(uiAddress);

					//The other bytes still change
					std::set<uint8_t> values[32];
					for(int frame = 0; frame < 5; frame++) {
						test.Run(1);
						isOk &= read(i) == value;
						if(block.Result >= 0 && (i & 0x1F) < 4) {
							isOk &= (uint8_t)(test.GetResult(block.Result + i / 32) >> ((i & 3) * 8)) == value;
						}
						for(uint32_t j = 0; j < 32; j++) {
							values[j].insert(read(start + j));
						}
					}
					for(uint32_t j = 0; j < 32; j++) {
						isOk &= (values[j].size() > 1) == (start + j != i);
					}

					//A frozen value can still be changed in the memory viewer
					memory->SetMemoryValue(block.Type, block.Offset + i, value ^ 0x55);
					test.Run(2);
					isOk &= read(i) == (value ^ 0x55);

					cpu->UpdateFrozenAddresses(address, address, false);
					isOk &= !isFrozen(address);
					bool hasChanged = false;
					for(int frame = 0; frame < 5; frame++) {
						test.Run(1);
						hasChanged |= read(i) != (value ^ 0x55);
					}
					isOk &= hasChanged;
					if(!isOk) {
						std::cout << "  " << block.Name << ": byte " << HexUtilities::ToHex((uint8_t)i) << "\n";
					}
					ok &= isOk;
				}
			}

			//A whole block
			uint32_t firstAddress = GetUiAddress(block.Type, block.Offset);
			uint32_t lastAddress = firstAddress + block.Starts.back() + 31;
			vector<uint8_t> expected;
			for(uint32_t i = 0; i < block.Starts.back() + 32; i++) {
				expected.push_back(read(i));
			}
			cpu->UpdateFrozenAddresses(firstAddress, lastAddress, true);
			test.Run(4);
			for(uint32_t i = 0; i < expected.size(); i++) {
				ok &= read(i) == expected[i];
			}

			//A state has other values: they are frozen, then
			std::stringstream state;
			test.Emu.Serialize(state, false, 0);
			memory->SetMemoryValue(block.Type, block.Offset, expected[0] ^ 0xFF);
			test.Run(1);
			ok &= read(0) == (expected[0] ^ 0xFF);
			test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false);
			test.Run(2);
			ok &= read(0) == expected[0];

			cpu->UpdateFrozenAddresses(firstAddress, lastAddress, false);
			test.Run(4);
			int changes = 0;
			for(uint32_t i = 0; i < 32; i++) {
				changes += read(i) != expected[i] ? 1 : 0;
			}
			ok &= changes > 16;
			Check(string("frozen memory: ") + block.Name, ok);
		}

		//Nothing stays frozen when the debugger is closed
		cpu->UpdateFrozenAddresses(0xD0140000, 0xD014000F, true);
		test.Run();
		uint32_t before = test.Read32(MemoryType::PsxWorkRam, 0x140000);
		test.Run();
		bool ok = test.Read32(MemoryType::PsxWorkRam, 0x140000) == before;
		test.Emu.StopDebugger();
		test.Run();
		Check("frozen memory: released with the debugger", ok && test.Read32(MemoryType::PsxWorkRam, 0x140000) != before);
	}

	void CheckMemoryViewer()
	{
		TestConsole test;
		if(!LoadProgram(test, "memory")) {
			return;
		}
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		test.Run(40);
		Check("memory viewer: all the memories", MemoryWindowCheck::Run(test.Emu));

		//Sizes, and the same values in the processor's memory
		bool ok = memory->GetMemorySize(MemoryType::PsxWorkRam) == 0x200000 && memory->GetMemorySize(MemoryType::PsxScratchpad) == 0x400;
		ok &= memory->GetMemorySize(MemoryType::PsxVideoRam) == 0x100000 && memory->GetMemorySize(MemoryType::PsxSoundRam) == 0x80000;
		ok &= memory->GetMemorySize(MemoryType::PsxMemoryCard1) == 0x20000 && memory->GetMemorySize(MemoryType::PsxMemoryCard2) == 0x20000;
		ok &= memory->GetMemorySize(MemoryType::PsxBootRom) == 0x80000 && memory->GetMemorySize(MemoryType::PsxMemory) == DebugUtilities::PsxMemorySize;
		for(uint32_t i = 0; i < 0x100; i++) {
			ok &= memory->GetMemoryValue(MemoryType::PsxWorkRam, 0x140100 + i) == i;
			ok &= memory->GetMemoryValue(MemoryType::PsxMemory, 0x140100 + i) == i;
			ok &= memory->GetMemoryValue(MemoryType::PsxScratchpad, 0x100 + i) == 255 - i;
			ok &= memory->GetMemoryValue(MemoryType::PsxMemory, DebugUtilities::PsxHardwarePosition + 0x100 + i) == 255 - i;
			ok &= memory->GetMemoryValue(MemoryType::PsxMemory, DebugUtilities::PsxBiosPosition + i) == memory->GetMemoryValue(MemoryType::PsxBootRom, i);
		}
		vector<uint8_t> values(0x100);
		memory->GetMemoryValues(MemoryType::PsxMemory, 0x140100, 0x1401FF, values.data());
		for(uint32_t i = 0; i < 0x100; i++) {
			ok &= values[i] == i;
		}
		//The first texture (see init_textures in the program), and the program itself
		ok &= memory->GetMemoryValue(MemoryType::PsxVideoRam, 640 * 2) == 0x00 && memory->GetMemoryValue(MemoryType::PsxVideoRam, 640 * 2 + 2) == 0x11;
		vector<char> program = ReadFile(_folder / "memory.exe");
		for(uint32_t i = 0; i < 0x400; i++) {
			ok &= memory->GetMemoryValue(MemoryType::PsxWorkRam, 0x10000 + i) == (uint8_t)program[2048 + i];
		}
		Check("memory viewer: values", ok);

		//Addresses: those of the games, and the positions in the memory viewer
		auto isSame = [&](uint32_t address, MemoryType type, int32_t offset, uint32_t displayAddress) {
			uint32_t position = DebugUtilities::GetPsxPosition(address);
			AddressInfo result = debugger->GetAbsoluteAddress({ (int32_t)position, MemoryType::PsxMemory });
			bool isOk = result.Type == type && result.Address == offset;
			if(offset >= 0) {
				AddressInfo reverse = debugger->GetRelativeAddress({ offset, type }, CpuType::Psx);
				isOk &= reverse.Type == MemoryType::PsxMemory && reverse.Address == (int32_t)position;
				isOk &= DebugUtilities::GetPsxAddress(position) == displayAddress && DebugUtilities::GetPsxPosition(position) == position && DebugUtilities::GetPsxPosition(displayAddress) == position;
			}
			if(!isOk) {
				std::cout << "  address " << HexUtilities::ToHex32(address) << ": position " << HexUtilities::ToHex32(position) << ", memory " << (int)result.Type << ", " << HexUtilities::ToHex32(result.Address) << "\n";
			}
			return isOk;
		};
		ok = isSame(0x80012345, MemoryType::PsxWorkRam, 0x12345, 0x80012345);
		ok &= isSame(0x00012345, MemoryType::PsxWorkRam, 0x12345, 0x80012345);
		ok &= isSame(0xA0012345, MemoryType::PsxWorkRam, 0x12345, 0x80012345);
		ok &= isSame(0x801FFFFF, MemoryType::PsxWorkRam, 0x1FFFFF, 0x801FFFFF);
		ok &= isSame(0x80212345, MemoryType::PsxWorkRam, 0x12345, 0x80012345);
		ok &= isSame(0x1F800000, MemoryType::PsxScratchpad, 0, 0x1F800000);
		ok &= isSame(0x9F8003FF, MemoryType::PsxScratchpad, 0x3FF, 0x1F8003FF);
		ok &= isSame(0x1F800400, MemoryType::None, -1, 0);
		ok &= isSame(0x1F801810, MemoryType::None, -1, 0);
		ok &= isSame(0xBFC00180, MemoryType::PsxBootRom, 0x180, 0xBFC00180);
		ok &= isSame(0x1FC7FFFF, MemoryType::PsxBootRom, 0x7FFFF, 0xBFC7FFFF);
		ok &= isSame(0x1F000000, MemoryType::None, -1, 0);
		ok &= isSame(0xFFFE0130, MemoryType::None, -1, 0);
		ok &= isSame(0x80800000, MemoryType::None, -1, 0);
		ok &= DebugUtilities::GetPsxAddress(DebugUtilities::GetPsxPosition(0x1F801810)) == 0x1F801810;
		Check("memory viewer: addresses", ok);

		//The program sees the changes at once
		ok = test.GetResult(1) == 0x11223344 && test.GetResult(2) == 0x55667788 && test.GetResult(3) == 0xAABBCCDD;
		memory->SetMemoryValue(MemoryType::PsxWorkRam, 0x140001, 0xAA);
		memory->SetMemoryValue(MemoryType::PsxMemory, 0x140002, 0xBB);
		memory->SetMemoryValue(MemoryType::PsxScratchpad, 0x003, 0xCC);
		memory->SetMemoryValue(MemoryType::PsxMemory, DebugUtilities::PsxHardwarePosition + 4, 0xDD);
		test.Run();
		ok &= test.GetResult(1) == 0x11BBAA44 && test.GetResult(3) == 0xCCBBCCDD && test.GetResult(4) == 0x010203DD;
		uint8_t newValues[4] = { 1, 2, 3, 4 };
		memory->SetMemoryValues(MemoryType::PsxWorkRam, 0x140002, newValues, 4);
		test.Run();
		ok &= test.GetResult(1) == 0x0201AA44 && test.GetResult(2) == 0x55660403;
		Check("memory viewer: changes seen by the program", ok);

		//Changes to the picture and to the textures can be seen
		auto isChanged = [&](uint32_t offset, uint8_t value) {
			uint8_t previousValue = test.Read8(MemoryType::PsxVideoRam, offset);
			test.Run(2);
			vector<uint32_t> before = test.GetPicture();
			memory->SetMemoryValue(MemoryType::PsxVideoRam, offset, value);
			test.Run(3);
			vector<uint32_t> after = test.GetPicture();
			int changes = 0;
			for(size_t i = 0; i < before.size(); i++) {
				changes += before[i] != after[i] ? 1 : 0;
			}
			memory->SetMemoryValue(MemoryType::PsxVideoRam, offset, previousValue);
			test.Run(3);
			return changes > 0 && test.GetPicture() == before;
		};
		Check("memory viewer: picture", isChanged((200 * 1024 + 100) * 2, 0xFF));
		Check("memory viewer: textures", isChanged((10 * 1024 + 641) * 2, 0x5A) && isChanged((150 * 1024 + 660) * 2 + 1, 0x7F));
		test.Emu.StopDebugger();
	}

	//Files of saved data in the test's folder
	static fs::path GetSaveFile(string name) { return fs::path(FolderUtilities::GetSaveFolder()) / name; }

	void CheckMemoryCards()
	{
		fs::remove_all(FolderUtilities::GetSaveFolder());
		bool ok = true;
		for(uint32_t start = 0; start < 3; start++) {
			TestConsole test;
			if(!LoadProgram(test, "cards")) {
				return;
			}
			ok &= test.RunUntilResult(0, 1, 120);
			//Number of times that the program was started before, in both cards, which are formatted
			ok &= test.GetResult(1) == start && test.GetResult(2) == start && test.GetResult(3) == 0x434D && test.GetResult(4) == 0x434D;
			if(start == 0) {
				//The files are written soon after the game has saved
				ok &= !fs::exists(GetSaveFile("cards_1.mcr"));
				test.Run(70);
				ok &= fs::exists(GetSaveFile("cards_1.mcr")) && fs::exists(GetSaveFile("cards_2.mcr"));
			}
		}

		//Same files as other emulators: 128 KB without a header
		for(int slot = 0; slot < 2; slot++) {
			vector<char> card = ReadFile(GetSaveFile("cards_" + std::to_string(slot + 1) + ".mcr"));
			ok &= card.size() == 0x20000;
			if(ok) {
				ok &= card[0] == 'M' && card[1] == 'C' && card[0x2000] == 'T' && card[0x2001] == 3 && (uint8_t)card[0x2010] == 0x30 + slot;
			}
		}
		Check("memory cards", ok);

		//A card of another emulator, and a file that isn't a card
		vector<char> card = ReadFile(GetSaveFile("cards_1.mcr"));
		card[0x2001] = 50;
		WriteFile(GetSaveFile("cards_1.mcr"), card);
		WriteFile(GetSaveFile("cards_2.mcr"), vector<char>(1000, 0));
		ok = true;
		{
			TestConsole test;
			ok &= LoadProgram(test, "cards") && test.RunUntilResult(0, 1, 120);
			ok &= test.GetResult(1) == 50 && test.GetResult(2) == 0;
		}

		//Without a card
		for(int i = 0; i < 4; i++) {
			TestConsole test;
			test.GetConfig().MemoryCard1 = i & 1;
			test.GetConfig().MemoryCard2 = i & 2;
			ok &= LoadProgram(test, "cards") && test.RunUntilResult(0, 1, 120);
			ok &= (test.GetResult(1) == 0xFFFFFFFF) == !(i & 1) && (test.GetResult(2) == 0xFFFFFFFF) == !(i & 2);
		}
		Check("memory cards: other files, no card", ok);

		//A game that doesn't save anything: no files
		fs::remove_all(FolderUtilities::GetSaveFolder());
		{
			TestConsole test;
			if(!LoadProgram(test, "memory")) {
				return;
			}
			test.Run(100);
		}
		Check("memory cards: no files for the other games", !fs::exists(GetSaveFile("memory_1.mcr")) && !fs::exists(GetSaveFile("memory_2.mcr")));
	}

	void CheckFiles()
	{
		//The same disc in all the formats
		bool ok = true;
		{
			std::ofstream list(_home / "list.m3u");
			list << "#EXTM3U\r\n"
				  << (_folder / "disc.cue").string() << "\r\n";
		}
		for(fs::path disc : { _folder / "disc.cue", _folder / "clone.ccd", _folder / "compressed.chd", _home / "list.m3u" }) {
			TestConsole test;
			if(!test.Load(disc)) {
				Check("file format: " + disc.extension().string(), false);
				continue;
			}
			SoundRecorder sound;
			test.RunUntilResult(20, 1, 1200);
			test.Run(60);
			test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
			test.Run(60);
			test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);

			//8 sectors with the expected data, 2 tracks, and the music (441 Hz: the signal goes above 0 441 times per second)
			uint32_t sum = 0;
			for(uint32_t sector = 200; sector < 208; sector++) {
				for(uint32_t i = 0; i < 512; i++) {
					sum += (sector * 0x01010101 + i * 0x00070003) * (i + 1);
				}
			}
			int crossings[2] = {};
			for(size_t i = 2; i < sound.Samples.size(); i++) {
				crossings[i & 1] += sound.Samples[i - 2] <= 0 && sound.Samples[i] > 0 ? 1 : 0;
			}
			double seconds = (double)sound.Samples.size() / 2 / sound.SampleRate;
			double left = crossings[0] / seconds;
			double right = crossings[1] / seconds;
			//The double speed: 150 sectors for each second (15734 lines of the picture)
			ok = test.GetResult(4) == 8 && test.GetResult(5) == sum && test.GetResult(2) == 2 && test.GetResult(3) == 0x0009 && test.GetResult(7) == 0x41454353 && std::abs((int)test.GetResult(6) - 105) < 5;
			ok &= std::abs(left - 441) < 5 && std::abs(right - 882) < 5;
			ok &= test.Emu.GetRomInfo().Format == RomFormat::PsxCdRom;
			if(!ok) {
				std::cout << "  " << test.GetResult(4) << " sectors, sum " << HexUtilities::ToHex32(test.GetResult(5)) << " (expected " << HexUtilities::ToHex32(sum) << "), " << left << " Hz, " << right << " Hz\n";
			}
			Check("file format: " + disc.extension().string(), ok);
		}

		//Programs: all the names
		ok = true;
		for(string extension : { ".exe", ".psx", ".psexe", ".EXE" }) {
			fs::copy_file(_folder / "memory.exe", _home / ("program" + extension), fs::copy_options::overwrite_existing);
			TestConsole test;
			ok &= test.Load(_home / ("program" + extension)) && test.Emu.GetRomInfo().Format == RomFormat::PsxExe;
			if(ok) {
				test.Run(40);
				ok &= test.GetResult(1) == 0x11223344;
			}
		}
		Check("file format: programs", ok);

		//Other discs and damaged files: not PlayStation games
		ok = true;
		WriteFile(_home / "other.iso", vector<char>(2048 * 300, 0x20));
		WriteFile(_home / "empty.chd", {});
		WriteFile(_home / "text.ccd", vector<char>(100, 'A'));
		WriteFile(_home / "nothing.m3u", vector<char>(1, '\n'));
		vector<char> windowsProgram(100000, 0);
		windowsProgram[0] = 'M';
		windowsProgram[1] = 'Z';
		WriteFile(_home / "windows.exe", windowsProgram);
		vector<char> damagedProgram = ReadFile(_folder / "memory.exe");
		damagedProgram.resize(1000);
		WriteFile(_home / "damaged.exe", damagedProgram);
		for(string name : { "other.cue", "missing.cue" }) {
			std::ofstream cue(_home / name);
			cue << "FILE \"" << (name == "other.cue" ? "other.iso" : "nofile.iso") << "\" BINARY\r\n  TRACK 01 MODE1/2048\r\n    INDEX 01 00:00:00\r\n";
		}
		for(string name : { "other.cue", "missing.cue", "empty.chd", "text.ccd", "nothing.m3u", "windows.exe", "damaged.exe" }) {
			TestConsole test;
			if(test.Load(_home / name)) {
				std::cout << "  loaded: " << name << "\n";
				ok = false;
			}
		}
		Check("other files", ok);
	}

	//The console's own BIOS can't be a part of the tests: this uses the built-in one, with the text that the original ones contain
	void CheckBios()
	{
		vector<char> bios;
		{
			TestConsole test;
			if(!LoadProgram(test, "memory")) {
				return;
			}
			ConsoleMemoryInfo memory = test.Emu.GetMemory(MemoryType::PsxBootRom);
			bios.assign((char*)memory.Memory, (char*)memory.Memory + memory.Size);
		}
		bool ok = bios.size() == 0x80000;
		auto writeBios = [&](string name, char marker, string text) {
			vector<char> data = bios;
			data[0x7FF00] = marker;
			memcpy(data.data() + 0x7FF32, text.c_str(), text.size() + 1);
			WriteFile(fs::path(FolderUtilities::GetFirmwareFolder()) / name, data);
		};
		auto getMarker = [&](PsxConfigBios mode, PsxConfigRegion region) {
			TestConsole test;
			test.GetConfig().Bios = mode;
			test.GetConfig().Region = region;
			if(!test.Load(_folder / "memory.exe")) {
				return '?';
			}
			test.Run(60);
			ok &= test.GetResult(1) == 0x11223344;
			char marker = (char)test.Read8(MemoryType::PsxBootRom, 0x7FF00);
			return marker == bios[0x7FF00] ? '-' : marker;
		};
		fs::remove_all(FolderUtilities::GetFirmwareFolder());
		fs::create_directories(FolderUtilities::GetFirmwareFolder());
		ok &= getMarker(PsxConfigBios::Auto, PsxConfigRegion::Auto) == '-' && getMarker(PsxConfigBios::Console, PsxConfigRegion::Auto) == '?';

		//Any name: the region is in the file
		writeBios("SCPH1001.BIN", 'u', "System ROM Version 2.2 12/04/95 A");
		writeBios("another name.rom", 'j', "System ROM Version 2.2 12/04/95 J");
		ok &= getMarker(PsxConfigBios::Auto, PsxConfigRegion::Auto) == 'u' && getMarker(PsxConfigBios::Console, PsxConfigRegion::NorthAmerica) == 'u';
		ok &= getMarker(PsxConfigBios::Auto, PsxConfigRegion::Japan) == 'j' && getMarker(PsxConfigBios::Auto, PsxConfigRegion::Europe) == '-';
		ok &= getMarker(PsxConfigBios::Console, PsxConfigRegion::Europe) == '?' && getMarker(PsxConfigBios::BuiltIn, PsxConfigRegion::Auto) == '-';

		//The file that was chosen in the settings comes first, whatever it contains
		writeBios("scph5501.bin", 'c', "Another BIOS");
		ok &= getMarker(PsxConfigBios::Auto, PsxConfigRegion::Auto) == 'c' && getMarker(PsxConfigBios::BuiltIn, PsxConfigRegion::Auto) == '-';
		fs::remove_all(FolderUtilities::GetFirmwareFolder());
		Check("BIOS", ok);
	}

	void CheckDiscs()
	{
		//A game with 2 discs, which have other data after the program
		vector<char> data = ReadFile(_folder / "disc.bin");
		fs::path discs[2];
		for(int i = 0; i < 2; i++) {
			string name = "Game (Disc " + std::to_string(i + 1) + ")";
			discs[i] = _home / (name + ".cue");
			for(size_t j = 200 * 2352; j < data.size(); j++) {
				if(j % 2352 >= 24 && j % 2352 < 24 + 2048) {
					data[j] += (char)(i * (j / 2352 + 1));
				}
			}
			WriteFile(_home / (name + ".bin"), data);
			std::ofstream cue(discs[i]);
			cue << "FILE \"" << name << ".bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\nFILE \"" << (_folder / "music.raw").string() << "\" BINARY\r\n  TRACK 02 AUDIO\r\n    PREGAP 00:02:00\r\n    INDEX 01 00:00:00\r\n";
		}

		TestConsole test;
		if(!test.Load(discs[0])) {
			Check("game with 2 discs", false);
			return;
		}
		vector<string> list = test.Console->GetDiscList();
		bool ok = list.size() == 2 && fs::path(list[0]) == discs[0] && fs::path(list[1]) == discs[1];
		ok &= fs::path(test.Console->GetCurrentDisc()) == discs[0];
		ok &= test.RunUntilResult(1, 1, 1200) && test.RunUntilResult(20, 1, 100);
		uint32_t firstSum = test.GetResult(5);

		//The game sees that the drive is open, and then the new disc
		auto changeDisc = [&](int number, uint32_t reads) {
			test.Console->ChangeDisc(discs[number].string());
			ok &= fs::path(test.Console->GetCurrentDisc()) == discs[number];
			bool isOpen = false;
			for(int i = 0; i < 1500 && (test.GetResult(1) != reads || test.GetResult(20) != 1); i++) {
				test.Run(1);
				isOpen |= test.GetResult(20) == 0;
			}
			ok &= isOpen && test.GetResult(1) == reads && test.GetResult(4) == 8;
			ok &= fs::path(test.Console->GetCurrentDisc()) == discs[number];
			return test.GetResult(5);
		};
		uint32_t secondSum = changeDisc(1, 2);
		ok &= secondSum != firstSum;
		Check("disc 2 in the drive", ok);

		//States know which disc is in the drive, and if it's open
		ok = true;
		std::stringstream state;
		test.Emu.Serialize(state, false, 0);
		ok &= changeDisc(0, 3) == firstSum;
		std::stringstream openState;
		test.Console->ChangeDisc(discs[1].string());
		test.Run(30);
		test.Emu.Serialize(openState, false, 0);
		ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
		ok &= fs::path(test.Console->GetCurrentDisc()) == discs[1] && test.GetResult(1) == 2;
		ok &= changeDisc(0, 3) == firstSum;
		ok &= test.Emu.Deserialize(openState, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
		ok &= fs::path(test.Console->GetCurrentDisc()) == discs[1];
		ok &= test.RunUntilResult(1, 4, 1500) && test.GetResult(5) == secondSum;
		Check("discs in save states", ok);

		//Both discs use the same memory cards: the card that the second disc's game finds is the first one's
		fs::remove_all(FolderUtilities::GetSaveFolder());
		ok = true;
		for(int i = 0; i < 2; i++) {
			TestConsole other;
			ok &= other.Load(discs[i]);
			if(ok) {
				ok &= other.Read8(MemoryType::PsxMemoryCard1, 0x5000) == (i == 0 ? 0 : 0x77);
				other.Console->WriteMemory(MemoryType::PsxMemoryCard1, 0x5000, 0x77);
			}
		}
		ok &= fs::exists(GetSaveFile("Game (Disc 1)_1.mcr")) && !fs::exists(GetSaveFile("Game (Disc 2)_1.mcr"));
		Check("both discs: same memory cards", ok);

		//A file that isn't there: the drive is empty, the game goes on
		test.Console->ChangeDisc((_home / "no such file.cue").string());
		test.Run(200);
		uint32_t frame = test.GetResult(0);
		test.Run(10);
		Check("missing disc", test.GetResult(0) > frame);
	}

	struct Recording
	{
		vector<uint32_t> Pictures;
		vector<uint32_t> Ram;
		vector<int16_t> Sound;

		bool operator==(const Recording& other) const { return Pictures == other.Pictures && Ram == other.Ram && Sound == other.Sound; }
	};

	//skipFirstPictures: an interlaced picture needs the lines of the ones before
	static Recording Record(TestConsole& test, int frames, bool skipFirstPictures = false)
	{
		Recording result;
		SoundRecorder sound;
		test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
		for(int i = 0; i < frames; i++) {
			test.Run(1);
			result.Pictures.push_back(i < 3 && skipFirstPictures ? 0 : GetChecksum(test.GetPicture()));
			result.Ram.push_back(GetRamChecksum(test));
		}
		test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
		result.Sound = sound.Samples;
		return result;
	}

	static bool IsSame(string name, const Recording& a, const Recording& b)
	{
		if(a == b) {
			return true;
		}
		for(size_t i = 0; i < a.Ram.size(); i++) {
			if(a.Ram[i] != b.Ram[i] || a.Pictures[i] != b.Pictures[i]) {
				std::cout << "  " << name << ": frame " << i << (a.Ram[i] != b.Ram[i] ? " RAM" : "") << (a.Pictures[i] != b.Pictures[i] ? " picture" : "") << "\n";
				return false;
			}
		}
		std::cout << "  " << name << ": sound\n";
		return false;
	}

	void CheckSaveStates()
	{
		for(string program : { "polygons", "modes", "input", "cards", "disc", "sound", "processor", "writes", "movie" }) {
			fs::remove_all(FolderUtilities::GetSaveFolder());
			bool ok = true;
			bool isInterlaced = program == "modes";
			//disc: while the drive reads the sectors, and while the music plays
			for(int start : program == "disc" ? vector<int> { 420, 450, 520, 700 } : vector<int> { 47 }) {
				std::stringstream state;
				Recording expected;
				{
					TestConsole test;
					if(!LoadProgram(test, program)) {
						return;
					}
					test.SetResult(2, program == "sound" ? 1 : 0);
					test.Run(start);
					test.Emu.Serialize(state, false, 0);
					expected = Record(test, 60, isInterlaced);

					//The same console, later
					state.seekg(0);
					ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
					ok &= IsSame("same console", Record(test, 60, isInterlaced), expected);
				}

				//Another console
				TestConsole test;
				if(!LoadProgram(test, program)) {
					return;
				}
				state.clear();
				state.seekg(0);
				ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
				ok &= IsSame("other console", Record(test, 60, isInterlaced), expected);
			}
			Check("save states: " + program, ok);
		}

		{
			//The states of the first PlayStation version don't have the byte that says which instruction of the current clock is next
			constexpr size_t instructionIndexOffset = 26;
			TestConsole test;
			bool ok = LoadProgram(test, "processor");
			test.Run(47);
			vector<uint8_t> state;
			ok &= test.Console->GetCore()->SaveState(state);
			Recording expected = Record(test, 30);
			ok &= state[0] == 2 && state[instructionIndexOffset] == 0;
			state[0] = 1;
			state.erase(state.begin() + instructionIndexOffset);
			ok &= test.Console->GetCore()->LoadState(state.data(), (uint32_t)state.size());
			ok &= IsSame("first version", Record(test, 30), expected);
			Check("save states: first version", ok);
		}

		//2 consoles, each one runs a few frames, then the other: they must not change each other
		TestConsole first;
		TestConsole second;
		bool ok = LoadProgram(first, "processor");
		Recording expected = Record(first, 60);
		ok &= LoadProgram(first, "processor") && LoadProgram(second, "processor");
		Recording results[2];
		int counts[2] = {};
		for(int i = 0; counts[0] < 60 || counts[1] < 60; i++) {
			TestConsole& test = i % 2 ? second : first;
			int frames = std::min(60 - counts[i % 2], 1 + i % 7);
			Recording result = Record(test, frames);
			Recording& target = results[i % 2];
			target.Pictures.insert(target.Pictures.end(), result.Pictures.begin(), result.Pictures.end());
			target.Ram.insert(target.Ram.end(), result.Ram.begin(), result.Ram.end());
			target.Sound.insert(target.Sound.end(), result.Sound.begin(), result.Sound.end());
			counts[i % 2] += frames;
		}
		ok &= results[0] == expected && results[1] == expected;
		Check("2 consoles in turns", ok);

		//A state of a game that isn't this one, or a damaged one
		std::stringstream state;
		first.Emu.Serialize(state, false, 0);
		string data = state.str();
		data.resize(data.size() / 2);
		std::stringstream damaged(data);
		first.Emu.Deserialize(damaged, SaveStateManager::FileFormatVersion, false);
		first.Run(5);
		state.seekg(0);
		ok = first.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
		first.Run(5);
		Check("damaged save state", ok);
	}

	void CheckReset()
	{
		TestConsole test;
		if(!LoadProgram(test, "memory")) {
			return;
		}
		test.Run(60);
		bool ok = test.GetResult(0) > 20;
		test.Console->Reset();
		test.Run(5);
		ok &= test.GetResult(0) < 20;
		test.Run(80);
		ok &= test.GetResult(0) > 20 && test.GetResult(1) == 0x11223344;
		Check("reset", ok);
	}

	void CheckPictures()
	{
		//Mode of the video chip (see test_modes): the size of the picture. The sizes that are twice as big are doubled in both directions.
		static const std::map<uint32_t, std::pair<uint32_t, uint32_t>> sizes = {
			{ 0x00, { 256, 240 } }, { 0x01, { 320, 240 } }, { 0x40, { 368, 240 } }, { 0x02, { 512, 480 } }, { 0x03, { 640, 480 } }, { 0x24, { 512, 480 } }, { 0x25, { 640, 480 } }, { 0x26, { 512, 480 } }, { 0x27, { 640, 480 } }, { 0x11, { 320, 240 } }, { 0x08, { 256, 256 } }, { 0x09, { 320, 256 } }, { 0x2F, { 640, 512 } }
		};
		for(int mode = 0; mode < 3; mode++) {
			TestConsole test;
			test.GetConfig().DeinterlaceMode = (PsxConfigDeinterlaceMode)mode;
			if(!LoadProgram(test, "modes")) {
				return;
			}
			bool ok = true;
			std::set<uint32_t> seen;
			uint32_t previous = 0xFFFFFFFF;
			int count = 0;
			for(int i = 0; i < 260; i++) {
				test.Run(1);
				uint32_t videoMode = test.GetResult(1);
				count = videoMode == previous ? count + 1 : 0;
				previous = videoMode;
				if(count != 5 || i < 60) {
					continue;
				}
				seen.insert(videoMode);
				PpuFrameInfo frame = test.Console->GetPpuFrame();
				auto [width, height] = sizes.at(videoMode);
				//24 bits: the picture isn't one, its colors only have to be there
				vector<uint32_t> picture = test.GetPicture();
				std::set<uint32_t> colors(picture.begin(), picture.end());
				bool isPal = videoMode & 0x08;
				if(frame.Width != width || frame.Height != height || colors.size() < 100 || std::abs(test.Console->GetFps() - (isPal ? 50 : 60)) > 1) {
					std::cout << "  mode " << HexUtilities::ToHex((uint8_t)videoMode) << ": " << frame.Width << "x" << frame.Height << " (expected " << width << "x" << height << "), " << colors.size() << " colors, " << test.Console->GetFps() << " FPS\n";
					ok = false;
				}
			}
			ok &= seen.size() == sizes.size();
			Check("pictures of all the video modes, setting " + std::to_string(mode), ok);
		}
	}

	template<typename T>
	static bool WaitFor(T condition, int seconds = 20)
	{
		for(int i = 0; i < seconds * 200; i++) {
			if(condition()) {
				return true;
			}
			std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(5));
		}
		return false;
	}

	void CheckRunningGame()
	{
		TestConsole test;
		test.Emu._isRunAheadFrame = false;
		if(!LoadProgram(test, "writes", true)) {
			return;
		}

		auto isRunning = [&]() {
			uint32_t frame = test.Emu.GetFrameCount();
			return WaitFor([&]() { return test.Emu.GetFrameCount() > frame + 5; });
		};
		bool ok = isRunning();

		//The memory viewer's windows, while the game runs
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		ok &= isRunning();
		for(int i = 0; i < 50; i++) {
			debugger->GetCpuDebugger(CpuType::Psx)->UpdateFrozenAddresses(0xD0140000, 0xD0140000, true);
			memory->SetMemoryValue(MemoryType::PsxWorkRam, 0x140000, i);
			ok &= isRunning() && memory->GetMemoryValue(MemoryType::PsxWorkRam, 0x140000) == i;
			debugger->GetCpuDebugger(CpuType::Psx)->UpdateFrozenAddresses(0xD0140000, 0xD0140000, false);
		}
		Check("running game: memory viewer", ok);

		//Pause, one frame, and go on
		ok = true;
		test.Emu.Pause();
		ok &= WaitFor([&]() { return debugger->IsPaused(); });
		uint32_t frame = test.Emu.GetFrameCount();
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(100));
		ok &= test.Emu.GetFrameCount() == frame;
		debugger->Step(CpuType::Psx, 1, StepType::PpuFrame);
		ok &= WaitFor([&]() { return test.Emu.GetFrameCount() == frame + 1; });
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(100));
		ok &= test.Emu.GetFrameCount() == frame + 1;
		test.Emu.Resume();
		ok &= isRunning();
		Check("running game: pause", ok);

		//Save states
		string stateFile = (fs::path(FolderUtilities::GetHomeFolder()) / "test.mss").string();
		ok = test.Emu.GetSaveStateManager()->SaveState(stateFile);
		frame = test.Emu.GetFrameCount();
		ok &= isRunning() && isRunning() && isRunning();
		uint32_t later = test.Emu.GetFrameCount();
		ok &= test.Emu.GetSaveStateManager()->LoadState(stateFile);
		ok &= later > frame + 10 && test.Emu.GetFrameCount() < frame + 10;
		ok &= isRunning();
		Check("running game: save states", ok);
		test.Emu.StopDebugger();
		ok = isRunning();
		Check("running game: debugger closed", ok);

		//Rewind
		test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 100;
		uint32_t startFrame = test.Emu.GetFrameCount();
		ok = WaitFor([&]() { return test.Emu.GetFrameCount() > startFrame + 300; }, 60);
		uint32_t lastFrame = test.Emu.GetFrameCount();
		test.Emu.GetRewindManager()->StartRewinding();
		ok &= WaitFor([&]() { return test.Emu.GetFrameCount() < lastFrame - 200; }, 60);
		test.Emu.GetRewindManager()->StopRewinding();
		ok &= WaitFor([&]() { return !test.Emu.GetRewindManager()->IsRewinding(); });
		ok &= test.Emu.GetFrameCount() < lastFrame - 50 && isRunning();
		test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 0;
		Check("running game: rewind", ok);

		//Reset, power cycle, then another game
		ok = isRunning();
		frame = test.Emu.GetFrameCount();
		test.InitDebugger();
		test.Emu.ReloadRom(true);
		ok &= isRunning() && test.Emu.GetFrameCount() < frame;
		ok &= LoadProgram(test, "polygons", true) && isRunning();
		test.Emu.StopDebugger();
		ok &= isRunning();

		//A second console while the first one runs, like the history viewer
		{
			TestConsole second;
			ok &= second.Load(_folder / "disc.cue");
			for(int i = 0; i < 500; i++) {
				second.Run(1);
			}
			//(Its memory can only be read while it is in the engine, and the first console can take the engine again at any time)
			ok &= WaitFor([&]() {
				second.Run(1);
				return second.GetResult(4) == 8;
			});
			ok &= isRunning();
		}
		ok &= isRunning();
		test.Emu.Stop(false);
		Check("running game: power cycle, other game, second console", ok);
	}

	void CheckDebugger()
	{
		DebuggerChecker checker([&](string name, bool ok) { Check(name, ok); });
		checker.Run(_folder);
	}

	void CheckKnownInstructions()
	{
		KnownInstructionChecker checker;
		bool ok = true;
		for(string program : { "debug", "processor", "polygons", "modes", "input", "cards", "sound", "movie", "writes", "memory" }) {
			ok &= checker.Run(_folder / (program + ".exe"));
		}
		Check("debugger: instructions that it already knows", ok);
	}

	void CheckInstructionAddresses()
	{
		EffectiveAddressChecker checker;
		bool ok = true;
		for(string program : { "debug", "processor", "polygons", "input", "cards", "sound", "movie", "writes" }) {
			ok &= checker.Run(_folder / (program + ".exe"), 20);
		}
		string missing = checker.GetMissingInstructions();
		if(!missing.empty()) {
			std::cout << "  instructions that weren't checked:\n"
						 << missing;
		}
		Check("debugger: addresses used by the instructions", ok && !checker.HasError() && missing.empty());
	}

public:
	FeatureChecks(fs::path folder, fs::path home) : _folder(folder), _home(home) {}

	int Run(const vector<string>& parts)
	{
		auto run = [&](const char* name, void (FeatureChecks::*check)()) {
			if(parts.empty() || std::find(parts.begin(), parts.end(), name) != parts.end()) {
				(this->*check)();
			}
		};

		KeyManager::RegisterKeyManager(&_keys);
		run("input", &FeatureChecks::CheckButtons);
		run("input", &FeatureChecks::CheckSticks);
		run("input", &FeatureChecks::CheckKeys);
		run("input", &FeatureChecks::CheckMouse);
		run("input", &FeatureChecks::CheckNeGcon);
		run("input", &FeatureChecks::CheckLightGuns);
		run("pictures", &FeatureChecks::CheckPictures);
		run("cheats", &FeatureChecks::CheckCheats);
		run("freeze", &FeatureChecks::CheckFrozenMemory);
		run("memory", &FeatureChecks::CheckMemoryViewer);
		run("cards", &FeatureChecks::CheckMemoryCards);
		run("files", &FeatureChecks::CheckFiles);
		run("files", &FeatureChecks::CheckBios);
		run("discs", &FeatureChecks::CheckDiscs);
		run("states", &FeatureChecks::CheckSaveStates);
		run("states", &FeatureChecks::CheckReset);
		run("thread", &FeatureChecks::CheckRunningGame);
		run("debugger", &FeatureChecks::CheckDebugger);
		run("known", &FeatureChecks::CheckKnownInstructions);
		run("addresses", &FeatureChecks::CheckInstructionAddresses);
		KeyManager::RegisterKeyManager(nullptr);
		return _failures == 0 ? 0 : 1;
	}
};
