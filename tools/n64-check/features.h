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
		bool loaded = test.Load(_folder / (program + ".z64"), startThread);
		if(!loaded) {
			Check(program + ": not loaded", false);
		}
		return loaded;
	}

	//The cartridge's boot program needs about 50 frames: then the test program starts, and counts its frames in result 0
	bool StartProgram(TestConsole& test, string program)
	{
		if(!LoadProgram(test, program)) {
			return false;
		}
		for(int i = 0; i < 100 && test.GetResult(0) < 3; i++) {
			test.Run(1);
		}
		return true;
	}

	//---- Controllers: what the program has received (see test_input in tests/N64/src/main.c) ----

	static uint32_t GetDeviceType(TestConsole& test, int port) { return test.GetResult(0x11 + port * 2); }
	static bool IsConnected(TestConsole& test, int port) { return test.GetResult(0x10 + port * 2) == 3; }
	static uint16_t GetPadButtons(TestConsole& test, int port) { return (uint16_t)(test.GetResult(0x21 + port * 2) >> 16); }
	static int8_t GetPadX(TestConsole& test, int port) { return (int8_t)(test.GetResult(0x21 + port * 2) >> 8); }
	static int8_t GetPadY(TestConsole& test, int port) { return (int8_t)test.GetResult(0x21 + port * 2); }

	//Order of N64Controller::Buttons
	static constexpr uint16_t ButtonBits[14] = { 0x0800, 0x0400, 0x0200, 0x0100, 0x1000, 0x2000, 0x0020, 0x0010, 0x8000, 0x4000, 0x0008, 0x0004, 0x0002, 0x0001 };

	enum class AccessoryOrder
	{
		Find = 1,
		StartVibration,
		StopVibration,
		Write,
		Read
	};

	static bool UseAccessory(TestConsole& test, AccessoryOrder order, int port)
	{
		test.SetResult(2, port);
		test.SetResult(1, (uint32_t)order);
		return test.RunUntilResult(1, 0, 10);
	}

	void CheckButtons()
	{
		TestConsole test;
		for(ControllerConfig* config : { &test.GetConfig().Port1, &test.GetConfig().Port2, &test.GetConfig().Port3, &test.GetConfig().Port4 }) {
			config->Type = ControllerType::N64Controller;
		}
		if(!StartProgram(test, "input")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(10);

		bool ok = true;
		for(int port = 0; port < 4; port++) {
			ok &= IsConnected(test, port) && (GetDeviceType(test, port) >> 8) == 0x0500 && GetPadButtons(test, port) == 0;
			for(int button = 0; button < N64Controller::ButtonCount; button++) {
				input.Buttons[port] = 1 << button;
				test.Run();
				for(int other = 0; other < 4; other++) {
					if(GetPadButtons(test, other) != (other == port ? ButtonBits[button] : 0)) {
						std::cout << "  button " << button << " of controller " << (port + 1) << ": " << HexUtilities::ToHex(GetPadButtons(test, other)) << " in controller " << (other + 1) << "\n";
						ok = false;
					}
				}
			}
			input.Buttons[port] = 0;
			test.Run();
		}
		Check("buttons", ok);

		//The stick
		ok = true;
		for(int port = 0; port < 4; port++) {
			for(auto [x, y] : { std::pair<int, int> { 0, 0 }, { 85, 0 }, { -85, 0 }, { 0, 85 }, { 0, -85 }, { 69, 69 }, { -69, -69 }, { 1, -1 }, { 0, 0 } }) {
				input.Stick[port][0] = x;
				input.Stick[port][1] = y;
				test.Run();
				if(GetPadX(test, port) != x || GetPadY(test, port) != y) {
					std::cout << "  stick " << x << "," << y << " -> " << (int)GetPadX(test, port) << "," << (int)GetPadY(test, port) << "\n";
					ok = false;
				}
			}
		}

		//L + R + Start: the controller's new center for the stick. It sends this instead of Start.
		input.Stick[0][0] = 50;
		input.Buttons[0] = (1 << N64Controller::L) | (1 << N64Controller::R) | (1 << N64Controller::Start);
		test.Run();
		ok &= GetPadButtons(test, 0) == 0x00B0 && GetPadX(test, 0) == 0;
		input.Buttons[0] = 0;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0 && GetPadX(test, 0) == 50;
		input.Stick[0][0] = 0;
		Check("stick", ok);

		//Nothing connected
		test.GetConfig().Port3.Type = ControllerType::None;
		test.Run(5);
		ok = IsConnected(test, 0) && IsConnected(test, 1) && !IsConnected(test, 2) && IsConnected(test, 3);
		test.GetConfig().Port3.Type = ControllerType::N64Controller;
		test.Run(5);
		ok &= IsConnected(test, 2);
		Check("controller connected and disconnected", ok);

		//The text of the movies has everything
		std::shared_ptr<BaseControlDevice> device = test.Console->GetControlManager()->GetControlDevice(0);
		N64Controller* controller = (N64Controller*)device.get();
		controller->SetAnalogValue(N64Controller::StickX, -70);
		controller->SetAnalogValue(N64Controller::StickY, 55);
		controller->SetBit(N64Controller::A);
		controller->SetBit(N64Controller::CRight);
		string text = controller->GetTextState();
		controller->SetTextState("0 0 ..............");
		ok = controller->GetAnalogValue(N64Controller::StickX) == 0 && !controller->IsPressed(N64Controller::A);
		controller->SetTextState(text);
		ok &= controller->GetAnalogValue(N64Controller::StickX) == -70 && controller->GetAnalogValue(N64Controller::StickY) == 55;
		ok &= controller->IsPressed(N64Controller::A) && controller->IsPressed(N64Controller::CRight) && !controller->IsPressed(N64Controller::B) && controller->GetTextState() == text;
		Check("text of the movies", ok);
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
		mapping.L = 7;
		mapping.R = 8;
		mapping.A = 9;
		mapping.B = 10;
		mapping.CustomKeys[N64Controller::KeyZ] = 6;
		for(uint16_t i = 0; i < 4; i++) {
			mapping.CustomKeys[N64Controller::KeyC + i] = 11 + i;
			mapping.CustomKeys[N64Controller::KeyStick + i] = 15 + i;
		}
		mapping.TurboA = 40;
		test.GetConfig().Port1.Keys.TurboSpeed = 2;
		if(!StartProgram(test, "input")) {
			return;
		}
		test.Run(10);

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
		ok &= getPad({ 1, 2, 9 }) == 0x8000 && getPad({ 3, 4, 9 }) == 0x8000 && getPad({ 1, 2, 3 }) == 0x0200;

		//The keys for the stick: the corners of its frame aren't as far as the sides
		auto isStick = [&](std::set<uint16_t> keys, int x, int y) {
			getPad(keys);
			bool isOk = GetPadX(test, 0) == x && GetPadY(test, 0) == y;
			if(!isOk) {
				std::cout << "  stick: " << (int)GetPadX(test, 0) << "," << (int)GetPadY(test, 0) << ", expected " << x << "," << y << "\n";
			}
			return isOk;
		};
		ok &= isStick({ 15 }, 0, 85) && isStick({ 16 }, 0, -85) && isStick({ 17 }, -85, 0) && isStick({ 18 }, 85, 0);
		ok &= isStick({ 15, 18 }, 69, 69) && isStick({ 16, 17 }, -69, -69) && isStick({ 15, 16 }, 0, 0) && isStick({}, 0, 0);

		//A gamepad's stick: half of the way, and a circle
		for(auto [x, y, expectedX, expectedY] : { std::tuple<double, double, int, int> { 0.5, 0, 43, 0 }, { 0, -0.25, 0, -21 }, { 0.70711, 0.70711, 69, 69 }, { 1, 1, 69, 69 }, { -0.70711, 0.70711, -69, 69 } }) {
			int stickX;
			int stickY;
			N64Controller::GetStickPosition(x, y, stickX, stickY);
			ok &= stickX == expectedX && stickY == expectedY;
		}

		//Turbo: pressed and released, again and again
		std::set<bool> states;
		_keys.PressedKeys = { 40 };
		for(int i = 0; i < 20; i++) {
			test.Run(1);
			states.insert((GetPadButtons(test, 0) & 0x8000) != 0);
		}
		ok &= states.size() == 2;
		_keys.PressedKeys.clear();
		Check("keyboard", ok);
	}

	void CheckMouse()
	{
		TestConsole test;
		test.GetConfig().Port1.Type = ControllerType::N64Mouse;
		if(!StartProgram(test, "input")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(10);
		bool ok = IsConnected(test, 0) && (GetDeviceType(test, 0) >> 8) == 0x0200;
		for(auto [dx, dy] : { std::pair<int16_t, int16_t> { 10, 0 }, { 0, 20 }, { -100, -50 }, { 0, 0 } }) {
			input.Movement = { dx, dy };
			test.Run();
			//Up is positive on this console
			ok &= GetPadX(test, 0) == dx && GetPadY(test, 0) == -dy;
		}
		input.Buttons[0] = 1 << N64Mouse::Left;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0x8000;
		input.Buttons[0] = 1 << N64Mouse::Right;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0x4000;
		input.Buttons[0] = 0;
		test.Run();
		ok &= GetPadButtons(test, 0) == 0;
		Check("mouse", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	//Files of saved data in the test's folder
	static fs::path GetSaveFile(string name) { return fs::path(FolderUtilities::GetSaveFolder()) / name; }

	void CheckAccessories()
	{
		fs::remove_all(FolderUtilities::GetSaveFolder());
		TestConsole test;
		test.GetConfig().Accessory1 = N64ConfigAccessory::ControllerPak;
		test.GetConfig().Accessory2 = N64ConfigAccessory::RumblePak;
		if(!StartProgram(test, "input")) {
			return;
		}
		test.Run(10);

		//The last byte of the answer says what is plugged in: 1 = something
		bool ok = (GetDeviceType(test, 0) & 3) == 1 && (GetDeviceType(test, 1) & 3) == 1;
		ok &= UseAccessory(test, AccessoryOrder::Find, 0) && test.GetResult(6) == 0;
		ok &= UseAccessory(test, AccessoryOrder::Find, 1) && test.GetResult(6) == 0x80;
		Check("accessories: types", ok);

		//Vibration
		ok = _keys.Vibration[0] == 0 && _keys.Vibration[1] == 0;
		ok &= UseAccessory(test, AccessoryOrder::StartVibration, 1);
		test.Run(2);
		ok &= _keys.Vibration[0] == 0xFFFF && _keys.Vibration[1] == 0xFFFF;
		test.GetConfig().Vibration = false;
		test.Run(2);
		ok &= _keys.Vibration[0] == 0;
		test.GetConfig().Vibration = true;
		test.Run(2);
		ok &= _keys.Vibration[0] == 0xFFFF;
		ok &= UseAccessory(test, AccessoryOrder::StopVibration, 1);
		test.Run(2);
		ok &= _keys.Vibration[0] == 0 && _keys.Vibration[1] == 0;
		Check("accessories: vibration", ok);

		//Controller Pak: the game writes 32 bytes at $1240, and reads them
		ok = !fs::exists(GetSaveFile("input_1.mpk"));
		ok &= UseAccessory(test, AccessoryOrder::Write, 0);
		ok &= UseAccessory(test, AccessoryOrder::Read, 0) && test.GetResult(5) == 0x01080F16 && test.GetResult(6) == 0xC5CCD3DA;
		ok &= test.Read32(MemoryType::N64ControllerPak1, 0x1240) == 0x01080F16 && test.Emu.GetMemory(MemoryType::N64ControllerPak1).Size == 0x8000;
		ok &= test.Emu.GetMemory(MemoryType::N64ControllerPak2).Size == 0;
		test.Run(130);
		vector<char> pak = ReadFile(GetSaveFile("input_1.mpk"));
		ok &= pak.size() == 0x8000 && !fs::exists(GetSaveFile("input_2.mpk"));
		if(ok) {
			ok &= pak[0x1240] == 0x01 && pak[0x125F] == (char)0xDA;
		}
		if(!ok) {
			std::cout << "  " << HexUtilities::ToHex32(test.GetResult(5)) << " " << HexUtilities::ToHex32(test.GetResult(6)) << ", file of " << pak.size() << " bytes, " << HexUtilities::ToHex32(test.Read32(MemoryType::N64ControllerPak1, 0x1240)) << "\n";
		}
		Check("accessories: Controller Pak", ok);

		//The file of another emulator, in controller 4, which is only connected later
		if(pak.size() == 0x8000) {
			pak[0x1240] = 0x77;
		}
		WriteFile(GetSaveFile("input_4.mpk"), pak);
		test.GetConfig().Accessory4 = N64ConfigAccessory::ControllerPak;
		test.GetConfig().Port4.Type = ControllerType::N64Controller;
		test.Run(5);
		ok = UseAccessory(test, AccessoryOrder::Read, 3) && test.GetResult(5) == 0x77080F16;

		//Unplugged and plugged in again
		test.GetConfig().Accessory1 = N64ConfigAccessory::None;
		test.Run(5);
		ok &= (GetDeviceType(test, 0) & 3) != 1;
		test.GetConfig().Accessory1 = N64ConfigAccessory::ControllerPak;
		test.Run(5);
		ok &= UseAccessory(test, AccessoryOrder::Read, 0) && test.GetResult(5) == 0x01080F16;
		Check("accessories: files, plugged in later", ok);

		//"Auto": what the game uses. Programs that aren't in the list of games have nothing.
		struct GameAccessories
		{
			const char* Code;
			uint32_t Expected[2]; //0 = none, 1 = Controller Pak, 2 = Rumble Pak
		};
		ok = true;
		for(const GameAccessories& game : { GameAccessories { "NSM", { 0, 0 } }, { "NKT", { 1, 1 } }, { "NFX", { 2, 2 } }, { "N2M", { 1, 2 } } }) {
			vector<char> rom = ReadFile(_folder / "input.z64");
			memcpy(rom.data() + 0x3B, game.Code, 3);
			WriteFile(_home / "game.z64", rom);
			TestConsole auto_;
			if(!auto_.Load(_home / "game.z64")) {
				ok = false;
				continue;
			}
			auto_.Run(70);
			for(int i = 0; i < 2; i++) {
				bool isPlugged = (GetDeviceType(auto_, i) & 3) == 1;
				UseAccessory(auto_, AccessoryOrder::Find, i);
				uint32_t type = isPlugged ? (auto_.GetResult(6) == 0x80 ? 2 : 1) : 0;
				if(type != game.Expected[i]) {
					std::cout << "  " << game.Code << ", controller " << (i + 1) << ": " << type << "\n";
					ok = false;
				}
			}
		}
		Check("accessories: automatic", ok);
	}

	//---- Picture ----

	static uint32_t GetPixel(TestConsole& test, double x, double y)
	{
		PpuFrameInfo frame = test.Console->GetPpuFrame();
		return ((uint32_t*)frame.FrameBuffer)[(int)(y * frame.Height) * frame.Width + (int)(x * frame.Width)];
	}

	static bool IsColor(uint32_t pixel, int r, int g, int b)
	{
		return std::abs((int)(pixel >> 16 & 0xFF) - r) <= 8 && std::abs((int)(pixel >> 8 & 0xFF) - g) <= 8 && std::abs((int)(pixel & 0xFF) - b) <= 8;
	}

	void CheckPictures()
	{
		static constexpr int bars[8][3] = { { 248, 248, 248 }, { 248, 248, 0 }, { 0, 248, 248 }, { 0, 248, 0 }, { 248, 0, 248 }, { 248, 0, 0 }, { 0, 0, 248 }, { 32, 32, 32 } };
		for(string program : { "video", "video-pal" }) {
			TestConsole test;
			if(!LoadProgram(test, program)) {
				return;
			}
			test.Run(70);
			bool isPal = program == "video-pal";
			bool ok = true;
			for(uint32_t mode : { 0, 1, 2, 3, 4, 0 }) {
				test.SetResult(1, mode);
				ok &= test.RunUntilResult(0, mode + 1, 60);
				test.Run(4);

				//Always the same size: this console's video chip makes 640 pixels for each line
				PpuFrameInfo frame = test.Console->GetPpuFrame();
				bool isOk = frame.Width == 640 && frame.Height == (isPal ? 576 : 480) && std::abs(test.Console->GetFps() - (mode == 4 ? (isPal ? 50 : 60) : (isPal ? 49.92 : (mode == 2 ? 59.94 : 59.83)))) < 0.1;
				for(int bar = 0; bar < 8 && mode != 1; bar++) {
					//PAL has more lines: the picture of these programs is in the middle
					uint32_t pixel = GetPixel(test, (bar + 0.25) / 8, 0.72);
					bool isBar = mode == 4 ? IsColor(pixel, 0, 0, 0) : IsColor(pixel, bars[bar][0], bars[bar][1], bars[bar][2]);
					if(!isBar) {
						std::cout << "  " << program << ", mode " << mode << ", bar " << bar << ": " << HexUtilities::ToHex32(pixel) << "\n";
						isOk = false;
					}
				}
				if(mode == 1) {
					//Red: from the left to the right. Green: from the top to the bottom.
					int top = isPal ? 47 : 0;
					int height = isPal ? 474 : 474;
					for(double x : { 0.1, 0.5, 0.9 }) {
						for(double y : { 0.2, 0.5, 0.8 }) {
							int expectedG = (int)((y * frame.Height - top) / height * 237 / 239 * 255);
							isOk &= IsColor(GetPixel(test, x, y), (int)((x * 640 - 8) / 2 * 255 / 319) + 3, expectedG, 0x40);
						}
					}
				}
				if(!isOk) {
					std::cout << "  " << program << ", mode " << mode << ": " << frame.Width << "x" << frame.Height << ", " << test.Console->GetFps() << " Hz\n";
				}
				ok &= isOk;
			}
			Check("pictures of the processor: " + program, ok);
		}

		//Resolutions: the same picture, with more details
		auto getPicture = [&](N64ConfigResolution resolution, bool supersampling, FrameInfo& size) {
			TestConsole test;
			test.GetConfig().Resolution = resolution;
			test.GetConfig().Supersampling = supersampling;
			LoadProgram(test, "graphics");
			test.Run(90);
			PpuFrameInfo frame = test.Console->GetPpuFrame();
			size = { frame.Width, frame.Height };
			return test.GetPicture();
		};
		FrameInfo size;
		vector<uint32_t> native = getPicture(N64ConfigResolution::Native, false, size);
		bool ok = size.Width == 640 && size.Height == 480;
		for(N64ConfigResolution resolution : { N64ConfigResolution::X2, N64ConfigResolution::X4 }) {
			for(bool supersampling : { false, true }) {
				vector<uint32_t> picture = getPicture(resolution, supersampling, size);
				uint32_t scale = supersampling ? 1 : (uint32_t)resolution;
				ok &= size.Width == 640 * scale && size.Height == 480 * scale;

				//Average of the pixels for each one of the normal picture
				int64_t difference = 0;
				uint32_t detailCount = 0;
				for(uint32_t y = 0; y < 480; y++) {
					for(uint32_t x = 0; x < 640; x++) {
						int sum[3] = {};
						bool isSame = true;
						uint32_t first = picture[y * scale * size.Width + x * scale];
						for(uint32_t i = 0; i < scale * scale; i++) {
							uint32_t pixel = picture[(y * scale + i / scale) * size.Width + x * scale + i % scale];
							isSame &= pixel == first;
							for(int c = 0; c < 3; c++) {
								sum[c] += (pixel >> (c * 8)) & 0xFF;
							}
						}
						for(int c = 0; c < 3; c++) {
							difference += std::abs(sum[c] / (int)(scale * scale) - (int)((native[y * 640 + x] >> (c * 8)) & 0xFF));
						}
						detailCount += supersampling ? (first != native[y * 640 + x]) : !isSame;
					}
				}
				double average = (double)difference / (640 * 480 * 3);
				if(average > 3 || detailCount < 1000) {
					std::cout << "  resolution " << (int)resolution << (supersampling ? ", supersampling" : "") << ": difference " << average << ", details: " << detailCount << "\n";
					ok = false;
				}
			}
		}
		Check("resolutions", ok);

		//Changes while the game runs: the next pictures have the new size, and the game doesn't notice it
		TestConsole changed;
		TestConsole reference;
		if(!LoadProgram(changed, "graphics")) {
			return;
		}
		changed.Run(70);
		changed.GetConfig().Resolution = N64ConfigResolution::X4;
		changed.Run(10);
		ok = changed.Console->GetPpuFrame().Width == 2560;
		changed.GetConfig().Resolution = N64ConfigResolution::Native;
		changed.Run(10);
		vector<uint32_t> picture = changed.GetPicture();
		uint32_t ram = GetRamChecksum(changed);
		ok &= LoadProgram(reference, "graphics");
		reference.Run(90);
		ok &= reference.GetPicture() == picture && GetRamChecksum(reference) == ram;
		Check("resolution changed while the game runs", ok);
	}

	//---- Cheats ----

	static bool SetCheats(TestConsole& test, vector<string> lines)
	{
		vector<CheatCode> codes;
		for(string line : lines) {
			line.erase(std::remove(line.begin(), line.end(), ' '), line.end());
			CheatCode code = {};
			code.Type = CheatType::N64GameShark;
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

	//The RSP is done before the graphics chip, which still has to draw the commands that the RSP sent. Resident Evil 2 stands still otherwise.
	void CheckOrderOfChips()
	{
		for(int windows = 0; windows < 4; windows++) {
			TestConsole test;
			if(!StartProgram(test, "rsp")) {
				return;
			}
			if(windows) {
				test.InitDebugger();
				test.OpenDebuggerWindow(windows & 1, windows & 2);
			}
			test.Run(40);
			uint32_t good = test.GetResult(0x70);
			uint32_t bad = test.GetResult(0x71);
			static constexpr const char* names[] = { "", ", with the debugger", ", with the RSP's debugger", ", with both debuggers" };
			Check(string("the RSP is done before the graphics chip") + names[windows], good > 30 && bad == 0);
			if(bad > 0) {
				std::cout << "     " << bad << " of " << (good + bad) << " times: the graphics chip was first\n";
			}
		}
	}

	void CheckCheats()
	{
		TestConsole test;
		if(!StartProgram(test, "memory")) {
			return;
		}
		test.Run(10);

		//A part of the memory that the program doesn't use, except for the value at $80320100, which it copies to result 3
		auto check = [&](const char* name, uint32_t first, uint32_t second) {
			test.Run();
			uint32_t values[2] = { test.Read32(MemoryType::N64WorkRam, 0x320100), test.Read32(MemoryType::N64WorkRam, 0x320104) };
			bool isOk = values[0] == first && values[1] == second && test.GetResult(3) == first >> 16;
			if(!isOk) {
				std::cout << "  " << name << ": " << HexUtilities::ToHex32(values[0]) << " " << HexUtilities::ToHex32(values[1]) << ", the program reads " << HexUtilities::ToHex32(test.GetResult(3)) << "\n";
			}
			return isOk;
		};
		auto reset = [&]() {
			SetCheats(test, {});
			static constexpr uint8_t values[8] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88 };
			for(int i = 0; i < 8; i++) {
				test.Console->WriteMemory(MemoryType::N64WorkRam, 0x320100 + i, values[i]);
			}
			test.Run();
		};
		reset();
		bool ok = check("start", 0x11223344, 0x55667788);
		ok &= SetCheats(test, { "81320100 ABCD", "80320103 00EF" }) && check("81, 80", 0xABCD33EF, 0x55667788);
		reset();
		ok &= SetCheats(test, { "A1320100 ABCD", "A0320103 00EF" }) && check("A1, A0", 0xABCD33EF, 0x55667788);

		//Conditions: the next code is only used when the memory has this value
		reset();
		ok &= SetCheats(test, { "D1320100 1122", "81320104 0001", "D1320100 1123", "81320106 0002" }) && check("D1", 0x11223344, 0x00017788);
		reset();
		ok &= SetCheats(test, { "D0320100 0011", "81320104 0001", "D0320101 0011", "81320106 0002" }) && check("D0", 0x11223344, 0x00017788);
		reset();
		ok &= SetCheats(test, { "D3320100 1122", "81320104 0001", "D3320100 1123", "81320106 0002" }) && check("D3", 0x11223344, 0x55660002);
		reset();
		ok &= SetCheats(test, { "D2320100 0011", "81320104 0001", "D2320101 0011", "81320106 0002" }) && check("D2", 0x11223344, 0x55660002);

		//Several conditions
		reset();
		ok &= SetCheats(test, { "D1320100 1122", "D1320102 3344", "81320104 0001", "D1320100 0000", "D1320102 3344", "81320106 0002" }) && check("2 conditions", 0x11223344, 0x00017788);

		//Several addresses: 4 times, 2 bytes further, the value + 1
		reset();
		ok &= SetCheats(test, { "50000402 0001", "81320100 0010" }) && check("50", 0x00100011, 0x00120013);

		//Turned off
		reset();
		ok &= check("no cheats", 0x11223344, 0x55667788);

		//Not a code
		for(string line : { "81320100", "81320100 ABC", "8132010G ABCD", "81320100 ABCDE", "" }) {
			ok &= !SetCheats(test, { line });
		}
		Check("cheats (GameShark)", ok);
	}

	//---- Frozen memory ----

	//See GetFreezeId in UI/Interop/MemoryTypeExtensions.cs
	static uint32_t GetUiAddress(MemoryType type, uint32_t offset)
	{
		switch(type) {
			case MemoryType::N64WorkRam: return 0xD0000000 | offset;
			case MemoryType::N64RspDmem: return 0xD1000000 | offset;
			default: return 0xD2000000 | offset;
		}
	}

	void CheckFrozenMemory()
	{
		struct Block
		{
			const char* Name;
			MemoryType Type;
			uint32_t Offset;
			uint32_t Size;
			int64_t Address; //The same memory in the processor's memory
		};

		//The program always writes to these places, with all the types of writes (see test_writes)
		const Block blocks[] = {
			{ "bytes", MemoryType::N64WorkRam, 0x310000, 32, 0x310000 },
			{ "bytes, with an address of the TLB", MemoryType::N64WorkRam, 0x310020, 32, 0x310020 },
			{ "16 bits", MemoryType::N64WorkRam, 0x310040, 32, 0x310040 },
			{ "16 bits, without the cache", MemoryType::N64WorkRam, 0x310060, 32, 0x310060 },
			{ "32 bits", MemoryType::N64WorkRam, 0x310080, 32, 0x310080 },
			{ "32 bits, without the cache", MemoryType::N64WorkRam, 0x3100A0, 32, 0x3100A0 },
			{ "64 bits", MemoryType::N64WorkRam, 0x3100C0, 16, 0x3100C0 },
			{ "64 bits, without the cache", MemoryType::N64WorkRam, 0x3100E0, 16, 0x3100E0 },
			{ "parts of 32 bits (SWL, SWR)", MemoryType::N64WorkRam, 0x310101, 6, 0x310101 },
			{ "parts of 64 bits (SDL, SDR)", MemoryType::N64WorkRam, 0x31010B, 10, 0x31010B },
			{ "fractions, 32 bits", MemoryType::N64WorkRam, 0x310120, 4, 0x310120 },
			{ "fractions, 32 bits, without the cache", MemoryType::N64WorkRam, 0x310130, 4, 0x310130 },
			{ "fractions, 64 bits", MemoryType::N64WorkRam, 0x310140, 8, 0x310140 },
			{ "fractions, 64 bits, without the cache", MemoryType::N64WorkRam, 0x310150, 8, 0x310150 },
			{ "SC", MemoryType::N64WorkRam, 0x310160, 4, 0x310160 },
			{ "copy from the RSP", MemoryType::N64WorkRam, 0x310180, 64, 0x310180 },
			{ "copy from the cartridge", MemoryType::N64WorkRam, 0x310200, 64, 0x310200 },
			{ "copy from the PIF", MemoryType::N64WorkRam, 0x310240, 1, 0x310240 },
			{ "graphics chip", MemoryType::N64WorkRam, 0x310280, 64, 0x310280 },
			{ "data memory of the RSP", MemoryType::N64RspDmem, 0x10, 4, DebugUtilities::N64RspPosition + 0x10 },
			{ "data memory of the RSP, copy", MemoryType::N64RspDmem, 0x800, 64, DebugUtilities::N64RspPosition + 0x800 },
			{ "code memory of the RSP", MemoryType::N64RspImem, 0x10, 4, DebugUtilities::N64RspPosition + 0x1010 },
		};

		TestConsole test;
		if(!StartProgram(test, "writes")) {
			return;
		}
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		IDebugger* cpu = debugger->GetCpuDebugger(CpuType::N64);
		test.Run(10);

		for(const Block& block : blocks) {
			bool ok = true;
			auto read = [&](uint32_t offset) { return test.Read8(block.Type, block.Offset + offset); };
			auto isFrozen = [&](uint32_t address) {
				bool frozen = false;
				cpu->GetFrozenState(address, address, &frozen);
				return frozen;
			};

			for(uint32_t i = 0; i < block.Size; i += block.Size > 16 ? 3 : 1) {
				uint32_t uiAddress = GetUiAddress(block.Type, block.Offset + i);
				uint32_t address = (i & 1) ? (uint32_t)block.Address + i : uiAddress;

				uint8_t value = 0x80 + i;
				memory->SetMemoryValue(block.Type, block.Offset + i, value);
				cpu->UpdateFrozenAddresses(address, address, true);
				bool isOk = isFrozen(address) && isFrozen(uiAddress);

				//The other bytes still change
				vector<std::set<uint8_t>> values(block.Size);
				for(int frame = 0; frame < 5; frame++) {
					test.Run(1);
					isOk &= read(i) == value;
					for(uint32_t j = 0; j < block.Size; j++) {
						values[j].insert(read(j));
					}
				}
				for(uint32_t j = 0; j < block.Size; j++) {
					isOk &= (values[j].size() > 1) == (j != i);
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
					std::cout << "  " << block.Name << ": byte " << HexUtilities::ToHex((uint8_t)i) << (hasChanged ? "" : ", still frozen") << ", number of values:";
					for(std::set<uint8_t>& byteValues : values) {
						std::cout << " " << byteValues.size();
					}
					std::cout << "\n";
				}
				ok &= isOk;
			}

			//A whole block
			uint32_t firstAddress = GetUiAddress(block.Type, block.Offset);
			uint32_t lastAddress = firstAddress + block.Size - 1;
			vector<uint8_t> expected;
			for(uint32_t i = 0; i < block.Size; i++) {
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
			uint32_t changes = 0;
			for(uint32_t i = 0; i < block.Size; i++) {
				changes += read(i) != expected[i] ? 1 : 0;
			}
			if(changes < (block.Size + 1) / 2) {
				std::cout << "  " << block.Name << ": only " << changes << " bytes change\n";
				ok = false;
			}
			Check(string("frozen memory: ") + block.Name, ok);
		}

		//Nothing stays frozen when the debugger is closed
		cpu->UpdateFrozenAddresses(0xD0310000, 0xD031000F, true);
		test.Run();
		uint32_t before = test.Read32(MemoryType::N64WorkRam, 0x310000);
		test.Run();
		bool ok = test.Read32(MemoryType::N64WorkRam, 0x310000) == before;
		test.Emu.StopDebugger();
		test.Run();
		Check("frozen memory: released with the debugger", ok && test.Read32(MemoryType::N64WorkRam, 0x310000) != before);
	}

	//---- Memory viewer ----

	void CheckMemoryViewer()
	{
		TestConsole test;
		test.GetConfig().Accessory1 = N64ConfigAccessory::ControllerPak;
		if(!StartProgram(test, "memory")) {
			return;
		}
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		test.Run(10);
		Check("memory viewer: all the memories", MemoryWindowCheck::Run(test.Emu));

		//Sizes, and the same values in the processor's memory
		bool ok = true;
		auto isEqual = [&](const char* name, uint32_t value, uint32_t expected) {
			if(value != expected) {
				std::cout << "  " << name << ": " << HexUtilities::ToHex32(value) << ", expected " << HexUtilities::ToHex32(expected) << "\n";
				ok = false;
			}
		};
		for(auto [type, size] : { std::pair<MemoryType, size_t> { MemoryType::N64WorkRam, 0x800000 }, { MemoryType::N64RspDmem, 0x1000 }, { MemoryType::N64RspImem, 0x1000 }, { MemoryType::N64PrgRom, fs::file_size(_folder / "memory.z64") }, { MemoryType::N64PifRam, 64 }, { MemoryType::N64ControllerPak1, 0x8000 }, { MemoryType::N64ControllerPak2, 0 }, { MemoryType::N64Memory, DebugUtilities::N64MemorySize }, { MemoryType::N64RspMemory, 0x2000 } }) {
			isEqual("size", memory->GetMemorySize(type), (uint32_t)size);
		}

		//Numbers that the program has written: some of them are only in the processor's cache. The upper byte comes first.
		for(uint32_t i = 1; i < 64; i++) {
			uint32_t expected = 0x01020304 * (i + 1);
			isEqual("work RAM", memory->GetMemoryValue32(MemoryType::N64WorkRam, 0x320000 + i * 4), expected);
			isEqual("work RAM of the processor", memory->GetMemoryValue32(MemoryType::N64Memory, 0x320000 + i * 4), expected);
			isEqual("work RAM, address", memory->GetMemoryValue32(MemoryType::N64Memory, 0x80320000 + i * 4), expected);
			isEqual("work RAM, 16 bits", memory->GetMemoryValue16(MemoryType::N64WorkRam, 0x320000 + i * 4), expected >> 16);
		}
		uint32_t counter = memory->GetMemoryValue32(MemoryType::N64WorkRam, 0x320000);
		test.Run(1);
		isEqual("counter", memory->GetMemoryValue32(MemoryType::N64WorkRam, 0x320000), counter + 1);
		isEqual("DMEM", memory->GetMemoryValue32(MemoryType::N64RspDmem, 0x40), 0xAABBCCDD);
		isEqual("DMEM, RSP", memory->GetMemoryValue32(MemoryType::N64RspMemory, 0x40), 0xAABBCCDD);
		isEqual("DMEM, processor", memory->GetMemoryValue32(MemoryType::N64Memory, 0xA4000040), 0xAABBCCDD);
		isEqual("IMEM", memory->GetMemoryValue32(MemoryType::N64RspImem, 0x80), 0x11223344);
		isEqual("IMEM, RSP", memory->GetMemoryValue32(MemoryType::N64RspMemory, 0x1080), 0x11223344);
		isEqual("IMEM, processor", memory->GetMemoryValue32(MemoryType::N64Memory, 0xA4001080), 0x11223344);
		vector<char> rom = ReadFile(_folder / "memory.z64");
		for(uint32_t i = 0; i < 0x400; i++) {
			isEqual("ROM", memory->GetMemoryValue(MemoryType::N64PrgRom, i), (uint8_t)rom[i]);
			isEqual("ROM, processor", memory->GetMemoryValue(MemoryType::N64Memory, 0xB0000000 + i), (uint8_t)rom[i]);
			//The start of the program, in the RAM
			isEqual("program", memory->GetMemoryValue(MemoryType::N64WorkRam, 0x400 + i), (uint8_t)rom[0x1000 + i]);
		}
		Check("memory viewer: values", ok);

		//The whole memories at once (memory search) have the same values
		ok = true;
		for(MemoryType type : { MemoryType::N64WorkRam, MemoryType::N64RspDmem, MemoryType::N64RspImem, MemoryType::N64PrgRom, MemoryType::N64ControllerPak1, MemoryType::N64PifRam, MemoryType::N64RspMemory, MemoryType::N64Memory }) {
			vector<uint8_t> state(memory->GetMemorySize(type));
			memory->GetMemoryState(type, state.data());
			for(uint32_t i = 0; i < state.size(); i += type == MemoryType::N64Memory ? 97 : 1) {
				if(state[i] != memory->GetMemoryValue(type, i)) {
					std::cout << "  memory " << (int)type << ", " << HexUtilities::ToHex32(i) << ": " << HexUtilities::ToHex(state[i]) << ", expected " << HexUtilities::ToHex(memory->GetMemoryValue(type, i)) << "\n";
					ok = false;
					break;
				}
			}
		}
		Check("memory viewer: memory search", ok);

		//Addresses: those of the games, and the positions in the memory viewer
		auto isSame = [&](uint32_t address, MemoryType type, int32_t offset, uint32_t displayAddress) {
			uint32_t position = DebugUtilities::GetN64Position(address);
			AddressInfo result = debugger->GetAbsoluteAddress({ (int32_t)position, MemoryType::N64Memory });
			bool isOk = result.Type == type && result.Address == offset;
			if(offset >= 0) {
				AddressInfo reverse = debugger->GetRelativeAddress({ offset, type }, CpuType::N64);
				isOk &= reverse.Type == MemoryType::N64Memory && reverse.Address == (int32_t)position;
				isOk &= DebugUtilities::GetN64Address(position) == displayAddress && DebugUtilities::GetN64Position(position) == position && DebugUtilities::GetN64Position(displayAddress) == position;
			}
			if(!isOk) {
				std::cout << "  address " << HexUtilities::ToHex32(address) << ": position " << HexUtilities::ToHex32(position) << ", memory " << (int)result.Type << ", " << HexUtilities::ToHex32(result.Address) << "\n";
			}
			return isOk;
		};
		ok = isSame(0x80012345, MemoryType::N64WorkRam, 0x12345, 0x80012345);
		ok &= isSame(0x00012345, MemoryType::N64WorkRam, 0x12345, 0x80012345);
		ok &= isSame(0xA0712345, MemoryType::N64WorkRam, 0x712345, 0x80712345);
		ok &= isSame(0xA4000010, MemoryType::N64RspDmem, 0x10, 0xA4000010);
		ok &= isSame(0xA4001FFF, MemoryType::N64RspImem, 0xFFF, 0xA4001FFF);
		ok &= isSame(0xB0000040, MemoryType::N64PrgRom, 0x40, 0xB0000040);
		ok &= isSame(0xBFC007C0, MemoryType::N64PifRam, 0, 0xBFC007C0);
		ok &= isSame(0xA4400010, MemoryType::None, -1, 0) && isSame(0xB3FFFFFF, MemoryType::None, -1, 0) && isSame(0xA8000000, MemoryType::None, -1, 0) && isSame(0x84900000, MemoryType::None, -1, 0) && isSame(0xC0000000, MemoryType::None, -1, 0);
		for(uint32_t address : { 0xA4040010u, 0xA4080000u, 0xA410000Cu, 0xA4200000u, 0xA4300008u, 0xA4400010u, 0xA4500004u, 0xA4600010u, 0xA4700000u, 0xA4800018u, 0xA3F00004u }) {
			ok &= DebugUtilities::GetN64Address(DebugUtilities::GetN64Position(address)) == address && DebugUtilities::GetN64Position(address - 0x20000000) == DebugUtilities::GetN64Position(address);
		}
		Check("memory viewer: addresses", ok);

		//The program sees the changes at once, also when the value is in its cache
		memory->SetMemoryValue(MemoryType::N64WorkRam, 0x320100, 0xAB);
		memory->SetMemoryValue(MemoryType::N64Memory, 0x80320101, 0xCD);
		test.Run();
		ok = test.GetResult(3) == 0xABCD;
		uint8_t newValues[4] = { 0, 0, 1, 0 };
		memory->SetMemoryValues(MemoryType::N64WorkRam, 0x320000, newValues, 4);
		test.Run(1);
		ok &= test.Read32(MemoryType::N64WorkRam, 0x320000) == 0x101;
		memory->SetMemoryValue(MemoryType::N64RspMemory, 0x1083, 0x99);
		ok &= test.Read32(MemoryType::N64RspImem, 0x80) == 0x11223399;
		Check("memory viewer: changes seen by the program", ok);

		//Changes to the picture can be seen
		vector<uint32_t> before = test.GetPicture();
		memory->SetMemoryValue(MemoryType::N64WorkRam, 0x100000 + (150 * 320 + 100) * 2, 0x0F);
		test.Run(3);
		ok = test.GetPicture() != before;
		Check("memory viewer: picture", ok);
		test.Emu.StopDebugger();
	}

	//---- Saves and files ----

	void CheckSaves()
	{
		struct SaveProgram
		{
			const char* Name;
			const char* Extension;
			uint32_t Size;
			uint32_t Type; //In the cartridge's header
			uint32_t Status; //What the memory says about itself
			uint32_t Position; //Where the program writes
			uint32_t Values[2]; //First and last 4 bytes there
		};
		fs::remove_all(FolderUtilities::GetSaveFolder());
		for(const SaveProgram& program : { SaveProgram { "saves-eeprom4k", ".eep", 0x200, 1, 0x80, 0x1F8, { 0xF8F9FAFB, 0xFCFDFEFF } }, { "saves-eeprom16k", ".eep", 0x800, 2, 0xC0, 0x7F8, { 0xF8F9FAFB, 0xFCFDFEFF } }, { "saves-sram", ".sra", 0x8000, 3, 0, 0x7E00, { 0x0104070A, 0xF5F8FBFE } }, { "saves-flash", ".fla", 0x20000, 5, 0x00C2001D, 0xC000, { 0x03080D12, 0x6F74797E } }, { "saves-sram128k", ".sra", 0x20000, 6, 0, 0x1FE00, { 0x0104070A, 0xF5F8FBFE } } }) {
			fs::path file = GetSaveFile(string(program.Name) + program.Extension);
			bool ok = true;
			for(int start = 0; start < 2; start++) {
				TestConsole test;
				if(!LoadProgram(test, program.Name)) {
					return;
				}
				ok &= test.Emu.GetMemory(MemoryType::N64SaveRam).Size == program.Size;
				ok &= test.RunUntilResult(0, 1, 600) && test.GetResult(1) == program.Type && test.GetResult(2) == program.Status;
				uint32_t previous[2] = { start == 0 ? 0xFFFFFFFF : program.Values[0], start == 0 ? 0xFFFFFFFF : program.Values[1] };
				ok &= test.GetResult(3) == previous[0] && test.GetResult(4) == previous[1];
				ok &= test.GetResult(5) == program.Values[0] && test.GetResult(6) == program.Values[1];
				if(start == 0) {
					//The file is written soon after the game has saved, and not only at the end
					test.Run(130);
					ok &= fs::exists(file);
				}
			}

			//Same files as other emulators: only the contents
			vector<char> data = ReadFile(file);
			ok &= data.size() == program.Size;
			if(ok) {
				uint32_t first = 0;
				for(int i = 0; i < 4; i++) {
					first = first << 8 | (uint8_t)data[program.Position + i];
				}
				ok &= first == program.Values[0];
			}
			Check(string("saves: ") + program.Name, ok);
		}

		//A game that doesn't save anything: no files
		{
			TestConsole test;
			if(!LoadProgram(test, "memory")) {
				return;
			}
			test.Run(100);
		}
		bool ok = true;
		for(string extension : { ".eep", ".sra", ".fla", "_1.mpk", ".rtc" }) {
			ok &= !fs::exists(GetSaveFile("memory" + extension));
		}

		//The type can be selected in the settings
		TestConsole test;
		test.GetConfig().SaveType = N64ConfigSaveType::Eeprom16K;
		ok &= LoadProgram(test, "memory") && test.Emu.GetMemory(MemoryType::N64SaveRam).Size == 0x800;
		Check("saves: no file, type in the settings", ok);
	}

	void CheckFiles()
	{
		//The 3 orders of the bytes, whatever the extension is
		bool ok = true;
		for(auto [source, name] : { std::pair<string, string> { "memory.z64", "game.z64" }, { "memory.n64", "game.n64" }, { "memory.v64", "game.v64" }, { "memory.v64", "game2.z64" }, { "memory.z64", "game.N64" }, { "memory.n64", "game.bin" } }) {
			fs::copy_file(_folder / source, _home / name, fs::copy_options::overwrite_existing);
			TestConsole test;
			if(!test.Load(_home / name)) {
				std::cout << "  not loaded: " << source << " as " << name << "\n";
				ok = false;
				continue;
			}
			test.Run(70);
			ok &= test.Read32(MemoryType::N64PrgRom, 0) == 0x80371240 && test.GetResult(0) > 3 && test.Emu.GetRomInfo().Format == RomFormat::N64;
		}
		Check("file formats", ok);

		//In a .zip file, like the application opens it
		string archive = (_home / "games.zip").string();
		{
			ZipWriter zip;
			zip.Initialize(archive);
			for(string name : { "memory.z64", "memory.n64", "memory.v64" }) {
				zip.AddFile((_folder / name).string(), name);
			}
			zip.AddFile((_folder / "memory.z64").string(), "readme.txt");
			zip.Save();
		}
		unique_ptr<ArchiveReader> reader = ArchiveReader::GetReader(archive);
		vector<string> games = reader ? reader->GetFileList(VirtualFile::RomExtensions) : vector<string>();
		ok = games.size() == 3;
		for(string& name : games) {
			TestConsole test;
			ok &= test.Load(VirtualFile(archive, name));
			if(test.Console) {
				test.Run(70);
				ok &= test.GetResult(0) > 3;
			}
		}
		Check("zipped games", ok);

		//Region: of the cartridge, or of the settings
		auto getFps = [&](string program, N64ConfigRegion region) {
			TestConsole test;
			test.GetConfig().Region = region;
			LoadProgram(test, program);
			test.Run(70);
			return (int)std::round(test.Console->GetFps());
		};
		ok = getFps("video", N64ConfigRegion::Auto) == 60 && getFps("video-pal", N64ConfigRegion::Auto) == 50;
		ok &= getFps("video", N64ConfigRegion::Pal) == 50 && getFps("video-pal", N64ConfigRegion::Ntsc) == 60;
		Check("region", ok);

		//4 MB without the Expansion Pak
		{
			TestConsole test;
			test.GetConfig().ExpansionPak = false;
			ok = StartProgram(test, "memory") && test.Emu.GetMemory(MemoryType::N64WorkRam).Size == 0x400000;
			test.Run(10);
			ok &= test.GetResult(0) > 3;
		}
		Check("without the Expansion Pak", ok);

		//Not games of this console
		ok = true;
		WriteFile(_home / "empty.z64", {});
		WriteFile(_home / "text.z64", vector<char>(5000, 'A'));
		WriteFile(_home / "small.z64", vector<char>(100, (char)0x80));
		for(string name : { "empty.z64", "text.z64", "small.z64", "missing.z64" }) {
			TestConsole test;
			if(test.Load(_home / name)) {
				std::cout << "  loaded: " << name << "\n";
				ok = false;
			}
		}
		Check("other files", ok);
	}

	//---- Save states ----

	struct Recording
	{
		vector<uint32_t> Pictures;
		vector<uint32_t> Ram;
		vector<int16_t> Sound;

		bool operator==(const Recording& other) const { return Pictures == other.Pictures && Ram == other.Ram && Sound == other.Sound; }
	};

	static Recording Record(TestConsole& test, int frames)
	{
		Recording result;
		SoundRecorder sound;
		//The samples are converted from the rate of the game: this must not depend on what was played before
		test.Emu.GetSoundMixer()->_resampler.reset(new SoundResampler(&test.Emu));
		test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
		for(int i = 0; i < frames; i++) {
			test.Run(1);
			//The picture of the first frame can be the one of the frame before the state
			result.Pictures.push_back(i == 0 ? 0 : GetChecksum(test.GetPicture()));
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
		for(string program : { "processor", "video", "graphics", "rsp", "sound", "input", "saves-eeprom16k", "saves-flash", "writes", "video-pal" }) {
			fs::remove_all(FolderUtilities::GetSaveFolder());
			bool ok = true;
			for(int start : { 20, 75 }) {
				std::stringstream state;
				Recording expected;
				{
					TestConsole test;
					if(!LoadProgram(test, program)) {
						return;
					}
					test.SetResult(1, program == "video" ? 2 : test.GetResult(1));
					test.Run(start);
					test.Emu.Serialize(state, false, 0);
					expected = Record(test, 30);

					//The same console, later
					state.seekg(0);
					ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
					ok &= IsSame("same console", Record(test, 30), expected);
				}

				//Another console
				TestConsole test;
				if(!LoadProgram(test, program)) {
					return;
				}
				state.clear();
				state.seekg(0);
				ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
				ok &= IsSame("other console", Record(test, 30), expected);
			}
			Check("save states: " + program, ok);
		}

		//2 consoles, each one runs a few frames, then the other: they must not change each other
		TestConsole first;
		TestConsole second;
		bool ok = LoadProgram(first, "graphics");
		Recording expected = Record(first, 80);
		ok &= LoadProgram(first, "graphics") && LoadProgram(second, "graphics");
		Recording results[2];
		int counts[2] = {};
		for(int i = 0; counts[0] < 80 || counts[1] < 80; i++) {
			TestConsole& test = i % 2 ? second : first;
			int frames = std::min(80 - counts[i % 2], 1 + i % 7);
			Recording result = Record(test, frames);
			Recording& target = results[i % 2];
			target.Ram.insert(target.Ram.end(), result.Ram.begin(), result.Ram.end());
			target.Sound.insert(target.Sound.end(), result.Sound.begin(), result.Sound.end());
			counts[i % 2] += frames;
		}
		for(Recording& result : results) {
			for(size_t i = 0; i < expected.Ram.size(); i++) {
				if(result.Ram[i] != expected.Ram[i]) {
					std::cout << "  console " << (&result - results + 1) << ": RAM of frame " << i << "\n";
					ok = false;
					break;
				}
			}
		}
		Check("2 consoles in turns", ok);

		//Devices, accessories and the vibration are parts of the state
		{
			TestConsole test;
			test.GetConfig().Accessory1 = N64ConfigAccessory::RumblePak;
			ok = StartProgram(test, "input");
			test.Run(5);
			ok &= UseAccessory(test, AccessoryOrder::StartVibration, 0);
			test.Run(3);
			ok &= _keys.Vibration[0] == 0xFFFF;
			std::stringstream state;
			test.Emu.Serialize(state, false, 0);
			ok &= UseAccessory(test, AccessoryOrder::StopVibration, 0);
			test.Run(3);
			ok &= _keys.Vibration[0] == 0;
			state.seekg(0);
			ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
			test.Run(3);
			ok &= _keys.Vibration[0] == 0xFFFF;
		}
		Check("save states: vibration", ok);

		//Another resolution: the state doesn't depend on it
		{
			TestConsole test;
			ok = StartProgram(test, "graphics");
			test.Run(10);
			std::stringstream state;
			test.Emu.Serialize(state, false, 0);
			Recording normal = Record(test, 20);
			TestConsole other;
			other.GetConfig().Resolution = N64ConfigResolution::X2;
			ok &= LoadProgram(other, "graphics");
			state.seekg(0);
			ok &= other.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
			ok &= Record(other, 20).Ram == normal.Ram && other.Console->GetPpuFrame().Width == 1280;
		}
		Check("save states: other resolution", ok);

		//Other settings of the console: the state can't be used
		{
			TestConsole test;
			ok = StartProgram(test, "memory");
			test.Run(10);
			std::stringstream state;
			test.Emu.Serialize(state, false, 0);
			TestConsole other;
			other.GetConfig().ExpansionPak = false;
			ok &= LoadProgram(other, "memory");
			other.Run(5);
			state.seekg(0);
			ok &= other.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) != DeserializeResult::Success;
			other.Run(5);

			//A damaged state
			string data = state.str();
			data.resize(data.size() / 2);
			std::stringstream damaged(data);
			test.Emu.Deserialize(damaged, SaveStateManager::FileFormatVersion, false);
			test.Run(5);
			state.clear();
			state.seekg(0);
			ok &= test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false) == DeserializeResult::Success;
			uint32_t frame = test.GetResult(0);
			test.Run(5);
			ok &= test.GetResult(0) > frame;
		}
		Check("save states: other settings, damaged state", ok);
	}

	void CheckReset()
	{
		TestConsole test;
		if(!StartProgram(test, "memory")) {
			return;
		}
		test.Run(60);
		bool ok = test.GetResult(0) > 30;
		test.Console->Reset();
		test.Run(70);
		//The boot program needs its time again, then the program counts from 0
		uint32_t count = test.GetResult(0);
		ok &= count < 60 && count > 3;
		test.Run(60);
		ok &= test.GetResult(0) == count + 60;
		Check("reset", ok);
	}

	//---- A game that runs in its own thread ----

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
		for(int i = 0; i < 20; i++) {
			debugger->GetCpuDebugger(CpuType::N64)->UpdateFrozenAddresses(0xD0310000, 0xD0310000, true);
			memory->SetMemoryValue(MemoryType::N64WorkRam, 0x310000, i);
			ok &= isRunning() && memory->GetMemoryValue(MemoryType::N64WorkRam, 0x310000) == i;
			debugger->GetCpuDebugger(CpuType::N64)->UpdateFrozenAddresses(0xD0310000, 0xD0310000, false);
		}
		Check("running game: memory viewer", ok);

		//Pause, one frame, and go on
		ok = true;
		test.Emu.Pause();
		ok &= WaitFor([&]() { return debugger->IsPaused(); });
		uint32_t frame = test.Emu.GetFrameCount();
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(100));
		ok &= test.Emu.GetFrameCount() == frame;
		debugger->Step(CpuType::N64, 1, StepType::PpuFrame);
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
		test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 200;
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

		//The settings of the picture, while the game runs
		test.Emu.GetSettings()->GetN64Config().Resolution = N64ConfigResolution::X2;
		ok = isRunning() && WaitFor([&]() { return test.Emu.GetVideoDecoder()->GetFrameInfo().Width == 1280; });
		test.Emu.GetSettings()->GetN64Config().Resolution = N64ConfigResolution::Native;
		ok &= isRunning() && WaitFor([&]() { return test.Emu.GetVideoDecoder()->GetFrameInfo().Width == 640; });
		Check("running game: resolution", ok);

		//Reset, power cycle, then another game
		ok = isRunning();
		frame = test.Emu.GetFrameCount();
		test.InitDebugger();
		test.Emu.ReloadRom(true);
		ok &= isRunning() && test.Emu.GetFrameCount() < frame;
		ok &= LoadProgram(test, "graphics", true) && isRunning();
		test.Emu.StopDebugger();
		ok &= isRunning();

		//A second console while the first one runs, like the history viewer
		{
			TestConsole second;
			ok &= LoadProgram(second, "processor");
			second.Run(90);
			//(Its memory can only be read while it is in the engine, and the first console can take the engine again at any time)
			ok &= WaitFor([&]() {
				second.Run(1);
				return second.GetResult(0) > 50 && second.GetResult(1) == 0;
			});
			ok &= isRunning();
		}
		ok &= isRunning();
		test.Emu.Stop(false);
		Check("running game: power cycle, other game, second console", ok);
	}

	void CheckDebugger()
	{
		DebuggerChecker([this](string name, bool ok) { Check(name, ok); }).Run(_folder);
	}

	void CheckKnownInstructions()
	{
		bool ok = true;
		for(const char* name : { "debug", "processor", "rsp", "graphics", "sound" }) {
			ok &= KnownInstructionChecker().Run(_folder / (string(name) + ".z64"));
		}
		Check("debugger: windows without the instructions that it already knows", ok);
	}

	void CheckInstructionAddresses()
	{
		bool ok = true;
		EffectiveAddressChecker checker;
		for(const char* name : { "debug", "rsp", "processor" }) {
			ok &= checker.Run(_folder / (string(name) + ".z64"), 50);
		}
		string missing = checker.GetMissingInstructions();
		if(!missing.empty()) {
			std::cout << "  instructions that weren't checked:" << missing << "\n";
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
		run("input", &FeatureChecks::CheckKeys);
		run("input", &FeatureChecks::CheckMouse);
		run("input", &FeatureChecks::CheckAccessories);
		run("pictures", &FeatureChecks::CheckPictures);
		run("pictures", &FeatureChecks::CheckOrderOfChips);
		run("cheats", &FeatureChecks::CheckCheats);
		run("freeze", &FeatureChecks::CheckFrozenMemory);
		run("memory", &FeatureChecks::CheckMemoryViewer);
		run("saves", &FeatureChecks::CheckSaves);
		run("files", &FeatureChecks::CheckFiles);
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
