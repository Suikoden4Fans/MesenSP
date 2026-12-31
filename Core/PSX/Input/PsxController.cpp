#include "pch.h"
#include "PSX/Input/PsxController.h"
#include "Shared/Emulator.h"
#include "Shared/InputHud.h"
#include "Shared/KeyManager.h"
#include "Utilities/StringUtilities.h"

//The state has the buttons (3 bytes), then one byte for each analog value
static constexpr int AnalogOffset = 3;

PsxController::PsxController(Emulator* emu, ControllerType type, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, type, port, keyMappings)
{
	_turboSpeed = keyMappings.TurboSpeed;
	if(HasSticks() || IsNeGcon()) {
		for(KeyMapping& keyMapping : _keyMappings) {
			AnalogKeys keys;
			for(int i = 0; i < 8; i++) {
				keys.Sticks[i] = AnalogKey(keyMapping.CustomKeys[CustomKeys::KeySticks + i]);
			}
			keys.L2 = AnalogKey(keyMapping.CustomKeys[CustomKeys::KeyL2]);
			keys.R2 = AnalogKey(keyMapping.CustomKeys[CustomKeys::KeyR2]);
			keys.L1 = AnalogKey(keyMapping.L);
			_analogKeys.push_back(keys);
		}
	}
}

string PsxController::GetKeyNames()
{
	return "UDLRSsXOQTlr12345";
}

void PsxController::InternalSetStateFromInput()
{
	bool turboOn = IsTurboOn(_turboSpeed);

	for(KeyMapping& keyMapping : _keyMappings) {
		SetPressedState(Buttons::Up, keyMapping.Up);
		SetPressedState(Buttons::Down, keyMapping.Down);
		SetPressedState(Buttons::Left, keyMapping.Left);
		SetPressedState(Buttons::Right, keyMapping.Right);
		SetPressedState(Buttons::Start, keyMapping.Start);
		SetPressedState(Buttons::Select, keyMapping.Select);
		SetPressedState(Buttons::Cross, keyMapping.A);
		SetPressedState(Buttons::Circle, keyMapping.B);
		SetPressedState(Buttons::Square, keyMapping.X);
		SetPressedState(Buttons::Triangle, keyMapping.Y);
		SetPressedState(Buttons::L1, keyMapping.L);
		SetPressedState(Buttons::R1, keyMapping.R);
		SetPressedState(Buttons::L2, keyMapping.CustomKeys[CustomKeys::KeyL2]);
		SetPressedState(Buttons::R2, keyMapping.CustomKeys[CustomKeys::KeyR2]);
		if(HasSticks()) {
			SetPressedState(Buttons::L3, keyMapping.CustomKeys[CustomKeys::KeyL3]);
			SetPressedState(Buttons::R3, keyMapping.CustomKeys[CustomKeys::KeyR3]);
			SetPressedState(Buttons::Analog, keyMapping.CustomKeys[CustomKeys::KeyAnalog]);
		}

		if(turboOn) {
			SetPressedState(Buttons::Cross, keyMapping.TurboA);
			SetPressedState(Buttons::Circle, keyMapping.TurboB);
			SetPressedState(Buttons::Square, keyMapping.TurboX);
			SetPressedState(Buttons::Triangle, keyMapping.TurboY);
			SetPressedState(Buttons::L1, keyMapping.TurboL);
			SetPressedState(Buttons::R1, keyMapping.TurboR);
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

	double sticks[8] = {};
	double l2 = 0;
	double r2 = 0;
	double l1 = 0;
	for(AnalogKeys& keys : _analogKeys) {
		for(int i = 0; i < 8; i++) {
			sticks[i] = std::max(sticks[i], keys.Sticks[i].GetPosition(_emu));
		}
		l2 = std::max(l2, keys.L2.GetPosition(_emu));
		r2 = std::max(r2, keys.R2.GetPosition(_emu));
		l1 = std::max(l1, keys.L1.GetPosition(_emu));
	}

	if(HasSticks()) {
		SetAnalogValue(AnalogInput::LeftX, (int)std::lround((sticks[3] - sticks[2]) * 127));
		SetAnalogValue(AnalogInput::LeftY, (int)std::lround((sticks[1] - sticks[0]) * 127));
		SetAnalogValue(AnalogInput::RightX, (int)std::lround((sticks[7] - sticks[6]) * 127));
		SetAnalogValue(AnalogInput::RightY, (int)std::lround((sticks[5] - sticks[4]) * 127));
	} else if(IsNeGcon()) {
		//The buttons I and II can also be used with the triggers of a gamepad
		SetAnalogValue(AnalogInput::LeftX, (int)std::lround((sticks[3] - sticks[2]) * 127));
		SetAnalogValue(AnalogInput::PressureI, IsPressed(Buttons::Cross) ? 255 : (int)std::lround(r2 * 255));
		SetAnalogValue(AnalogInput::PressureII, IsPressed(Buttons::Square) ? 255 : (int)std::lround(l2 * 255));
		SetAnalogValue(AnalogInput::PressureL, IsPressed(Buttons::L1) ? 255 : (int)std::lround(l1 * 255));
	}
}

int PsxController::GetAnalogValue(AnalogInput input)
{
	auto lock = _stateLock.AcquireSafe();
	EnsureCapacity((AnalogOffset + AnalogInput::AnalogCount) * 8 - 1);
	uint8_t value = _state.State[AnalogOffset + input];
	return IsNeGcon() && input != AnalogInput::LeftX ? value : (int8_t)value;
}

void PsxController::SetAnalogValue(AnalogInput input, int value)
{
	auto lock = _stateLock.AcquireSafe();
	EnsureCapacity((AnalogOffset + AnalogInput::AnalogCount) * 8 - 1);
	_state.State[AnalogOffset + input] = (uint8_t)(IsNeGcon() && input != AnalogInput::LeftX ? std::clamp(value, 0, 255) : std::clamp(value, -127, 127));
}

//Movies: the 4 analog values, then the buttons. The digital controller only has buttons.
string PsxController::GetTextState()
{
	auto lock = _stateLock.AcquireSafe();
	string text;
	if(_type != ControllerType::PsxController) {
		for(int i = 0; i < AnalogInput::AnalogCount; i++) {
			text += std::to_string(GetAnalogValue((AnalogInput)i)) + " ";
		}
	}
	return text + BaseControlDevice::GetTextState();
}

void PsxController::SetTextState(string state)
{
	auto lock = _stateLock.AcquireSafe();
	vector<string> values = StringUtilities::Split(state, ' ');
	BaseControlDevice::SetTextState(values.empty() ? "" : values.back());
	for(int i = 0; i < AnalogInput::AnalogCount && values.size() > AnalogInput::AnalogCount; i++) {
		SetAnalogValue((AnalogInput)i, atoi(values[i].c_str()));
	}
}

//-127 to 127: 0 to 255, the center is 128
static uint8_t ToStickPosition(int value)
{
	return (uint8_t)(value < 0 ? 128 + value * 128 / 127 : 128 + value);
}

void PsxController::GetDeviceInput(PsxDeviceInput& input)
{
	static constexpr uint32_t bits[] = {
		PsxButtons::Up, PsxButtons::Down, PsxButtons::Left, PsxButtons::Right, PsxButtons::Start, PsxButtons::Select, PsxButtons::Cross, PsxButtons::Circle, PsxButtons::Square, PsxButtons::Triangle, PsxButtons::L1, PsxButtons::R1, PsxButtons::L2, PsxButtons::R2, PsxButtons::L3, PsxButtons::R3, PsxButtons::Analog
	};

	if(IsNeGcon()) {
		input.Type = PsxDeviceType::NeGcon;
		for(uint8_t i = 0; i <= Buttons::Start; i++) {
			input.Buttons |= IsPressed(i) ? bits[i] : 0;
		}
		input.Buttons |= IsPressed(Buttons::Circle) ? PsxButtons::NeGconA : 0;
		input.Buttons |= IsPressed(Buttons::Triangle) ? PsxButtons::NeGconB : 0;
		input.Buttons |= IsPressed(Buttons::R1) ? PsxButtons::NeGconR : 0;
		input.Twist = ToStickPosition(GetAnalogValue(AnalogInput::LeftX));
		input.Pressure[0] = (uint8_t)GetAnalogValue(AnalogInput::PressureI);
		input.Pressure[1] = (uint8_t)GetAnalogValue(AnalogInput::PressureII);
		input.Pressure[2] = (uint8_t)GetAnalogValue(AnalogInput::PressureL);
		return;
	}

	input.Type = HasSticks() ? PsxDeviceType::DualShock : PsxDeviceType::ControlPad;
	for(uint8_t i = 0; i < Buttons::ButtonCount; i++) {
		input.Buttons |= IsPressed(i) ? bits[i] : 0;
	}
	if(HasSticks()) {
		input.LeftX = ToStickPosition(GetAnalogValue(AnalogInput::LeftX));
		input.LeftY = ToStickPosition(GetAnalogValue(AnalogInput::LeftY));
		input.RightX = ToStickPosition(GetAnalogValue(AnalogInput::RightX));
		input.RightY = ToStickPosition(GetAnalogValue(AnalogInput::RightY));
	}
}

void PsxController::InternalDrawController(InputHud& hud)
{
	hud.DrawOutline(41, 17);

	hud.DrawButton(5, 4, 2, 2, IsPressed(Buttons::Up));
	hud.DrawButton(5, 8, 2, 2, IsPressed(Buttons::Down));
	hud.DrawButton(3, 6, 2, 2, IsPressed(Buttons::Left));
	hud.DrawButton(7, 6, 2, 2, IsPressed(Buttons::Right));

	hud.DrawButton(33, 9, 2, 2, IsPressed(Buttons::Cross));
	hud.DrawButton(36, 6, 2, 2, IsPressed(Buttons::Circle));
	hud.DrawButton(30, 6, 2, 2, IsPressed(Buttons::Square));
	hud.DrawButton(33, 3, 2, 2, IsPressed(Buttons::Triangle));

	hud.DrawButton(2, 1, 4, 1, IsPressed(Buttons::L1));
	hud.DrawButton(35, 1, 4, 1, IsPressed(Buttons::R1));
	if(!IsNeGcon()) {
		hud.DrawButton(8, 1, 4, 1, IsPressed(Buttons::L2));
		hud.DrawButton(29, 1, 4, 1, IsPressed(Buttons::R2));
		hud.DrawButton(15, 7, 3, 2, IsPressed(Buttons::Select));
	}
	hud.DrawButton(23, 7, 3, 2, IsPressed(Buttons::Start));

	if(HasSticks() || IsNeGcon()) {
		//The sticks: squares that move around their center
		int leftX = GetAnalogValue(AnalogInput::LeftX);
		int leftY = IsNeGcon() ? 0 : GetAnalogValue(AnalogInput::LeftY);
		hud.DrawButton(12 + leftX * 2 / 127, 12 + leftY * 2 / 127, 2, 2, leftX != 0 || leftY != 0 || IsPressed(Buttons::L3));
		if(HasSticks()) {
			int rightX = GetAnalogValue(AnalogInput::RightX);
			int rightY = GetAnalogValue(AnalogInput::RightY);
			hud.DrawButton(27 + rightX * 2 / 127, 12 + rightY * 2 / 127, 2, 2, rightX != 0 || rightY != 0 || IsPressed(Buttons::R3));
		}
	}

	hud.DrawNumber(_port + 1, 19, 2);
}

vector<DeviceButtonName> PsxController::GetKeyNameAssociations()
{
	vector<DeviceButtonName> names = {
		{ "up", Buttons::Up },
		{ "down", Buttons::Down },
		{ "left", Buttons::Left },
		{ "right", Buttons::Right },
		{ "start", Buttons::Start },
		{ "select", Buttons::Select },
		{ "cross", Buttons::Cross },
		{ "circle", Buttons::Circle },
		{ "square", Buttons::Square },
		{ "triangle", Buttons::Triangle },
		{ "l1", Buttons::L1 },
		{ "r1", Buttons::R1 },
		{ "l2", Buttons::L2 },
		{ "r2", Buttons::R2 },
	};
	if(HasSticks()) {
		names.push_back({ "l3", Buttons::L3 });
		names.push_back({ "r3", Buttons::R3 });
		names.push_back({ "analog", Buttons::Analog });
	}
	return names;
}
