#include "pch.h"
#include "N64/Input/N64Controller.h"
#include "Shared/Emulator.h"
#include "Shared/InputHud.h"
#include "Shared/KeyManager.h"
#include "Utilities/StringUtilities.h"

//The state has the buttons (2 bytes), then one byte for each analog value
static constexpr int AnalogOffset = 2;

N64Controller::N64Controller(Emulator* emu, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, ControllerType::N64Controller, port, keyMappings)
{
	_turboSpeed = keyMappings.TurboSpeed;
	for(KeyMapping& keyMapping : _keyMappings) {
		AnalogKeys keys;
		for(int i = 0; i < 4; i++) {
			keys.Stick[i] = AnalogKey(keyMapping.CustomKeys[CustomKeys::KeyStick + i]);
		}
		_analogKeys.push_back(keys);
	}
}

string N64Controller::GetKeyNames()
{
	return "UDLRSZlrAB1234";
}

void N64Controller::InternalSetStateFromInput()
{
	bool turboOn = IsTurboOn(_turboSpeed);

	for(KeyMapping& keyMapping : _keyMappings) {
		SetPressedState(Buttons::Up, keyMapping.Up);
		SetPressedState(Buttons::Down, keyMapping.Down);
		SetPressedState(Buttons::Left, keyMapping.Left);
		SetPressedState(Buttons::Right, keyMapping.Right);
		SetPressedState(Buttons::Start, keyMapping.Start);
		SetPressedState(Buttons::A, keyMapping.A);
		SetPressedState(Buttons::B, keyMapping.B);
		SetPressedState(Buttons::L, keyMapping.L);
		SetPressedState(Buttons::R, keyMapping.R);
		SetPressedState(Buttons::Z, keyMapping.CustomKeys[CustomKeys::KeyZ]);
		for(int i = 0; i < 4; i++) {
			SetPressedState((uint8_t)(Buttons::CUp + i), keyMapping.CustomKeys[CustomKeys::KeyC + i]);
		}

		if(turboOn) {
			SetPressedState(Buttons::A, keyMapping.TurboA);
			SetPressedState(Buttons::B, keyMapping.TurboB);
			SetPressedState(Buttons::L, keyMapping.TurboL);
			SetPressedState(Buttons::R, keyMapping.TurboR);
		}
	}

	//If both U+D or L+R are pressed at the same time, act as if neither is pressed: games don't expect it
	if(IsPressed(Buttons::Up) && IsPressed(Buttons::Down)) {
		ClearBit(Buttons::Down);
		ClearBit(Buttons::Up);
	}
	if(IsPressed(Buttons::Left) && IsPressed(Buttons::Right)) {
		ClearBit(Buttons::Left);
		ClearBit(Buttons::Right);
	}

	double stick[4] = {};
	for(AnalogKeys& keys : _analogKeys) {
		for(int i = 0; i < 4; i++) {
			stick[i] = std::max(stick[i], keys.Stick[i].GetPosition(_emu));
		}
	}
	int x;
	int y;
	GetStickPosition(stick[3] - stick[2], stick[0] - stick[1], x, y);
	SetAnalogValue(AnalogInput::StickX, x);
	SetAnalogValue(AnalogInput::StickY, y);
}

void N64Controller::GetStickPosition(double x, double y, int& stickX, int& stickY)
{
	//Position of the sides and of the corners of the frame: measured with controllers in a good state
	constexpr double side = 85;
	constexpr double corner = 69;

	stickX = 0;
	stickY = 0;
	double length = std::hypot(x, y);
	if(length > 0) {
		double cos = std::abs(x) / length;
		double sin = std::abs(y) / length;
		double edge = side / (std::max(cos, sin) + std::min(cos, sin) * (side - corner) / corner);
		double position = std::min(length, 1.0) * edge / length;
		stickX = (int)std::lround(x * position);
		stickY = (int)std::lround(y * position);
	}
}

int N64Controller::GetAnalogValue(AnalogInput input)
{
	auto lock = _stateLock.AcquireSafe();
	EnsureCapacity((AnalogOffset + AnalogInput::AnalogCount) * 8 - 1);
	return (int8_t)_state.State[AnalogOffset + input];
}

void N64Controller::SetAnalogValue(AnalogInput input, int value)
{
	auto lock = _stateLock.AcquireSafe();
	EnsureCapacity((AnalogOffset + AnalogInput::AnalogCount) * 8 - 1);
	_state.State[AnalogOffset + input] = (uint8_t)std::clamp(value, -127, 127);
}

//Movies: the position of the stick, then the buttons
string N64Controller::GetTextState()
{
	auto lock = _stateLock.AcquireSafe();
	return std::to_string(GetAnalogValue(AnalogInput::StickX)) + " " + std::to_string(GetAnalogValue(AnalogInput::StickY)) + " " + BaseControlDevice::GetTextState();
}

void N64Controller::SetTextState(string state)
{
	auto lock = _stateLock.AcquireSafe();
	vector<string> values = StringUtilities::Split(state, ' ');
	BaseControlDevice::SetTextState(values.empty() ? "" : values.back());
	if(values.size() > AnalogInput::AnalogCount) {
		SetAnalogValue(AnalogInput::StickX, atoi(values[0].c_str()));
		SetAnalogValue(AnalogInput::StickY, atoi(values[1].c_str()));
	}
}

void N64Controller::GetDeviceInput(N64DeviceInput& input)
{
	static constexpr uint16_t bits[] = {
		N64Buttons::Up, N64Buttons::Down, N64Buttons::Left, N64Buttons::Right, N64Buttons::Start, N64Buttons::Z, N64Buttons::L, N64Buttons::R, N64Buttons::A, N64Buttons::B, N64Buttons::CUp, N64Buttons::CDown, N64Buttons::CLeft, N64Buttons::CRight
	};

	input.Type = N64DeviceType::Controller;
	for(uint8_t i = 0; i < Buttons::ButtonCount; i++) {
		input.Buttons |= IsPressed(i) ? bits[i] : 0;
	}
	input.X = (int8_t)GetAnalogValue(AnalogInput::StickX);
	input.Y = (int8_t)GetAnalogValue(AnalogInput::StickY);
}

void N64Controller::InternalDrawController(InputHud& hud)
{
	hud.DrawOutline(41, 17);

	hud.DrawButton(5, 4, 2, 2, IsPressed(Buttons::Up));
	hud.DrawButton(5, 8, 2, 2, IsPressed(Buttons::Down));
	hud.DrawButton(3, 6, 2, 2, IsPressed(Buttons::Left));
	hud.DrawButton(7, 6, 2, 2, IsPressed(Buttons::Right));

	hud.DrawButton(33, 3, 2, 2, IsPressed(Buttons::CUp));
	hud.DrawButton(33, 7, 2, 2, IsPressed(Buttons::CDown));
	hud.DrawButton(31, 5, 2, 2, IsPressed(Buttons::CLeft));
	hud.DrawButton(35, 5, 2, 2, IsPressed(Buttons::CRight));

	hud.DrawButton(28, 11, 2, 2, IsPressed(Buttons::A));
	hud.DrawButton(25, 8, 2, 2, IsPressed(Buttons::B));

	hud.DrawButton(2, 1, 5, 1, IsPressed(Buttons::L));
	hud.DrawButton(34, 1, 5, 1, IsPressed(Buttons::R));
	hud.DrawButton(13, 7, 2, 2, IsPressed(Buttons::Z));
	hud.DrawButton(19, 8, 3, 2, IsPressed(Buttons::Start));

	//The stick: a square that moves around its center
	int x = GetAnalogValue(AnalogInput::StickX);
	int y = GetAnalogValue(AnalogInput::StickY);
	hud.DrawButton(19 + x * 2 / 85, 12 - y * 2 / 85, 2, 2, x != 0 || y != 0);

	hud.DrawNumber(_port + 1, 19, 2);
}

vector<DeviceButtonName> N64Controller::GetKeyNameAssociations()
{
	return {
		{ "up", Buttons::Up },
		{ "down", Buttons::Down },
		{ "left", Buttons::Left },
		{ "right", Buttons::Right },
		{ "start", Buttons::Start },
		{ "z", Buttons::Z },
		{ "l", Buttons::L },
		{ "r", Buttons::R },
		{ "a", Buttons::A },
		{ "b", Buttons::B },
		{ "cUp", Buttons::CUp },
		{ "cDown", Buttons::CDown },
		{ "cLeft", Buttons::CLeft },
		{ "cRight", Buttons::CRight },
	};
}
