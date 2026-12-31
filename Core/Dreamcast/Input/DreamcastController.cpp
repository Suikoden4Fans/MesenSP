#include "pch.h"
#include "Dreamcast/Input/DreamcastController.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/InputHud.h"
#include "Shared/KeyManager.h"
#include "Utilities/StringUtilities.h"

//The state has the buttons (2 bytes), then one byte for each analog value
static constexpr int AnalogOffset = 2;

DreamcastController::DreamcastController(Emulator* emu, ControllerType type, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, type, port, keyMappings)
{
	_turboSpeed = keyMappings.TurboSpeed;
	for(KeyMapping& keyMapping : _keyMappings) {
		//These 4 keys have no other use with this controller (see DreamcastControllerView.axaml)
		uint16_t stickKeys[4] = { keyMapping.U, keyMapping.D, keyMapping.Select, keyMapping.GenericKey1 };
		AnalogKeys keys;
		for(int i = 0; i < 4; i++) {
			keys.Stick[i] = AnalogKey(stickKeys[i]);
		}
		keys.Triggers[0] = AnalogKey(keyMapping.L);
		keys.Triggers[1] = AnalogKey(keyMapping.R);
		_analogKeys.push_back(keys);
	}
}

string DreamcastController::GetKeyNames()
{
	return "UDLRSABXYZC";
}

void DreamcastController::InternalSetStateFromInput()
{
	bool turboOn = IsTurboOn(_turboSpeed);
	bool isStick = _type == ControllerType::DreamcastArcadeStick;

	for(KeyMapping& keyMapping : _keyMappings) {
		SetPressedState(Buttons::Up, keyMapping.Up);
		SetPressedState(Buttons::Down, keyMapping.Down);
		SetPressedState(Buttons::Left, keyMapping.Left);
		SetPressedState(Buttons::Right, keyMapping.Right);
		SetPressedState(Buttons::Start, keyMapping.Start);
		SetPressedState(Buttons::A, keyMapping.A);
		SetPressedState(Buttons::B, keyMapping.B);
		SetPressedState(Buttons::X, keyMapping.X);
		SetPressedState(Buttons::Y, keyMapping.Y);
		if(isStick) {
			SetPressedState(Buttons::Z, keyMapping.L);
			SetPressedState(Buttons::C, keyMapping.R);
		}

		if(turboOn) {
			SetPressedState(Buttons::A, keyMapping.TurboA);
			SetPressedState(Buttons::B, keyMapping.TurboB);
			SetPressedState(Buttons::X, keyMapping.TurboX);
			SetPressedState(Buttons::Y, keyMapping.TurboY);
		}
	}

	double stick[4] = {};
	double triggers[2] = {};
	for(AnalogKeys& keys : _analogKeys) {
		for(int i = 0; i < 4; i++) {
			stick[i] = std::max(stick[i], keys.Stick[i].GetPosition(_emu));
		}
		for(int i = 0; i < 2; i++) {
			triggers[i] = std::max(triggers[i], keys.Triggers[i].GetPosition(_emu));
		}
	}

	if(isStick) {
		//Only one stick: it has the directions of both settings
		for(uint8_t i = 0; i < 4; i++) {
			SetPressedState(Buttons::Up + i, stick[i] >= 0.5);
		}
	} else {
		SetAnalogValue(AnalogInput::StickX, (int)std::lround((stick[3] - stick[2]) * 127));
		SetAnalogValue(AnalogInput::StickY, (int)std::lround((stick[1] - stick[0]) * 127));
		SetAnalogValue(AnalogInput::TriggerL, (int)std::lround(triggers[0] * 255));
		SetAnalogValue(AnalogInput::TriggerR, (int)std::lround(triggers[1] * 255));
	}
}

int DreamcastController::GetAnalogValue(AnalogInput input)
{
	auto lock = _stateLock.AcquireSafe();
	EnsureCapacity((AnalogOffset + AnalogInput::Count) * 8 - 1);
	uint8_t value = _state.State[AnalogOffset + input];
	return input <= AnalogInput::StickY ? (int8_t)value : value;
}

void DreamcastController::SetAnalogValue(AnalogInput input, int value)
{
	auto lock = _stateLock.AcquireSafe();
	EnsureCapacity((AnalogOffset + AnalogInput::Count) * 8 - 1);
	_state.State[AnalogOffset + input] = (uint8_t)(input <= AnalogInput::StickY ? std::clamp(value, -127, 127) : std::clamp(value, 0, 255));
}

//Movies: the 4 analog values, then the buttons
string DreamcastController::GetTextState()
{
	auto lock = _stateLock.AcquireSafe();
	string text;
	for(int i = 0; i < AnalogInput::Count; i++) {
		text += std::to_string(GetAnalogValue((AnalogInput)i)) + " ";
	}
	return text + BaseControlDevice::GetTextState();
}

void DreamcastController::SetTextState(string state)
{
	auto lock = _stateLock.AcquireSafe();
	vector<string> values = StringUtilities::Split(state, ' ');
	BaseControlDevice::SetTextState(values.empty() ? "" : values.back());
	for(int i = 0; i < AnalogInput::Count && values.size() > AnalogInput::Count; i++) {
		SetAnalogValue((AnalogInput)i, atoi(values[i].c_str()));
	}
}

void DreamcastController::GetDeviceInput(DreamcastDeviceInput& input)
{
	static constexpr uint32_t bits[] = {
		DreamcastButtons::Up, DreamcastButtons::Down, DreamcastButtons::Left, DreamcastButtons::Right, DreamcastButtons::Start, DreamcastButtons::A, DreamcastButtons::B, DreamcastButtons::X, DreamcastButtons::Y, DreamcastButtons::Z, DreamcastButtons::C
	};

	input.Type = _type == ControllerType::DreamcastArcadeStick ? DreamcastDeviceType::ArcadeStick : DreamcastDeviceType::Controller;
	for(uint8_t i = 0; i <= Buttons::C; i++) {
		if(IsPressed(i)) {
			input.Buttons |= bits[i];
		}
	}
	input.StickX = (int16_t)(GetAnalogValue(AnalogInput::StickX) * 258);
	input.StickY = (int16_t)(GetAnalogValue(AnalogInput::StickY) * 258);
	input.LeftTrigger = (uint8_t)GetAnalogValue(AnalogInput::TriggerL);
	input.RightTrigger = (uint8_t)GetAnalogValue(AnalogInput::TriggerR);
}

void DreamcastController::InternalDrawController(InputHud& hud)
{
	hud.DrawOutline(37, 14);

	hud.DrawButton(5, 5, 2, 2, IsPressed(Buttons::Up));
	hud.DrawButton(5, 9, 2, 2, IsPressed(Buttons::Down));
	hud.DrawButton(3, 7, 2, 2, IsPressed(Buttons::Left));
	hud.DrawButton(7, 7, 2, 2, IsPressed(Buttons::Right));

	hud.DrawButton(28, 9, 3, 3, IsPressed(Buttons::A));
	hud.DrawButton(32, 6, 3, 3, IsPressed(Buttons::B));
	hud.DrawButton(24, 6, 3, 3, IsPressed(Buttons::X));
	hud.DrawButton(28, 3, 3, 3, IsPressed(Buttons::Y));

	if(_type == ControllerType::DreamcastArcadeStick) {
		hud.DrawButton(20, 3, 3, 2, IsPressed(Buttons::Z));
		hud.DrawButton(20, 6, 3, 2, IsPressed(Buttons::C));
	} else {
		//The stick: a square that moves around its center
		int x = GetAnalogValue(AnalogInput::StickX);
		int y = GetAnalogValue(AnalogInput::StickY);
		hud.DrawButton(13 + x * 2 / 127, 5 + y * 2 / 127, 3, 3, x != 0 || y != 0);
		hud.DrawButton(3, 0, 6, 2, GetAnalogValue(AnalogInput::TriggerL) > 0);
		hud.DrawButton(28, 0, 6, 2, GetAnalogValue(AnalogInput::TriggerR) > 0);
	}

	hud.DrawButton(17, 11, 4, 2, IsPressed(Buttons::Start));
	hud.DrawNumber(_port + 1, 18, 5);
}

vector<DeviceButtonName> DreamcastController::GetKeyNameAssociations()
{
	vector<DeviceButtonName> names = {
		{ "up", Buttons::Up },
		{ "down", Buttons::Down },
		{ "left", Buttons::Left },
		{ "right", Buttons::Right },
		{ "start", Buttons::Start },
		{ "a", Buttons::A },
		{ "b", Buttons::B },
		{ "x", Buttons::X },
		{ "y", Buttons::Y },
	};
	if(_type == ControllerType::DreamcastArcadeStick) {
		names.push_back({ "z", Buttons::Z });
		names.push_back({ "c", Buttons::C });
	}
	return names;
}
