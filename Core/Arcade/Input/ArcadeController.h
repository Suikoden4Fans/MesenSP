#pragma once
#include "pch.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"
#include "Shared/InputHud.h"

//Controls of a player: joystick, up to 6 buttons, start and coin, and a dial for some games
class ArcadeController : public BaseControlDevice
{
public:
	enum Buttons
	{
		Up = 0,
		Down,
		Left,
		Right,
		Button1,
		Button2,
		Button3,
		Button4,
		Button5,
		Button6,
		Start,
		Coin,
		TurnLeft,
		TurnRight
	};

	//Order of the keys in KeyMapping::CustomKeys (see ArcadeKeyMapping in UI/Config/ArcadeConfig.cs)
	enum CustomKeys
	{
		KeyFighting = 0, //Buttons 1-6 in the games that use all of them: 3 punches, then 3 kicks
		KeyTurnLeft = 6,
		KeyTurnRight
	};

private:
	uint32_t _turboSpeed = 0;
	uint8_t _buttonCount = 0;

protected:
	string GetKeyNames() override
	{
		return "UDLR123456SC<>";
	}

	void InternalSetStateFromInput() override
	{
		bool turboOn = IsTurboOn(_turboSpeed);
		for(KeyMapping& keyMapping : _keyMappings) {
			SetPressedState(Buttons::Up, keyMapping.Up);
			SetPressedState(Buttons::Down, keyMapping.Down);
			SetPressedState(Buttons::Left, keyMapping.Left);
			SetPressedState(Buttons::Right, keyMapping.Right);
			SetPressedState(Buttons::Start, keyMapping.Start);
			SetPressedState(Buttons::Coin, keyMapping.Select);
			SetPressedState(Buttons::TurnLeft, keyMapping.CustomKeys[KeyTurnLeft]);
			SetPressedState(Buttons::TurnRight, keyMapping.CustomKeys[KeyTurnRight]);

			if(_buttonCount > 4) {
				for(int i = 0; i < 6; i++) {
					SetPressedState(Buttons::Button1 + i, keyMapping.CustomKeys[KeyFighting + i]);
				}
			} else {
				SetPressedState(Buttons::Button1, keyMapping.A);
				SetPressedState(Buttons::Button2, keyMapping.B);
				SetPressedState(Buttons::Button3, keyMapping.X);
				SetPressedState(Buttons::Button4, keyMapping.Y);
				if(turboOn) {
					SetPressedState(Buttons::Button1, keyMapping.TurboA);
					SetPressedState(Buttons::Button2, keyMapping.TurboB);
					SetPressedState(Buttons::Button3, keyMapping.TurboX);
					SetPressedState(Buttons::Button4, keyMapping.TurboY);
				}
			}
		}

		//A joystick can't be in opposite directions at the same time
		if(IsPressed(Buttons::Up) && IsPressed(Buttons::Down)) {
			ClearBit(Buttons::Up);
			ClearBit(Buttons::Down);
		}
		if(IsPressed(Buttons::Left) && IsPressed(Buttons::Right)) {
			ClearBit(Buttons::Left);
			ClearBit(Buttons::Right);
		}
	}

public:
	ArcadeController(Emulator* emu, uint8_t port, KeyMappingSet keyMappings, uint8_t buttonCount) : BaseControlDevice(emu, ControllerType::ArcadeController, port, keyMappings)
	{
		_turboSpeed = keyMappings.TurboSpeed;
		_buttonCount = buttonCount;
	}

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	void InternalDrawController(InputHud& hud) override
	{
		hud.DrawOutline(41, 14);

		hud.DrawButton(5, 3, 3, 3, IsPressed(Buttons::Up));
		hud.DrawButton(5, 9, 3, 3, IsPressed(Buttons::Down));
		hud.DrawButton(2, 6, 3, 3, IsPressed(Buttons::Left));
		hud.DrawButton(8, 6, 3, 3, IsPressed(Buttons::Right));
		hud.DrawButton(5, 6, 3, 3, false);

		hud.DrawButton(14, 3, 5, 3, IsPressed(Buttons::Coin));
		hud.DrawButton(14, 8, 5, 3, IsPressed(Buttons::Start));

		int rowLength = _buttonCount > 4 ? 3 : 2;
		for(int i = 0; i < 6 && i < std::max<int>(_buttonCount, 1); i++) {
			hud.DrawButton(23 + (i % rowLength) * 6, 2 + (i / rowLength) * 6, 4, 4, IsPressed(Buttons::Button1 + i));
		}

		hud.DrawNumber(_port + 1, 36, 12 - 3);
	}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "up", Buttons::Up },
			{ "down", Buttons::Down },
			{ "left", Buttons::Left },
			{ "right", Buttons::Right },
			{ "button1", Buttons::Button1 },
			{ "button2", Buttons::Button2 },
			{ "button3", Buttons::Button3 },
			{ "button4", Buttons::Button4 },
			{ "button5", Buttons::Button5 },
			{ "button6", Buttons::Button6 },
			{ "start", Buttons::Start },
			{ "coin", Buttons::Coin },
			{ "turnLeft", Buttons::TurnLeft },
			{ "turnRight", Buttons::TurnRight },
		};
	}
};
