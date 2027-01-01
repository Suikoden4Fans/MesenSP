#pragma once
#include "pch.h"
#include "N64/Input/IN64Device.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/KeyManager.h"

class N64Mouse : public BaseControlDevice, public IN64Device
{
public:
	enum Buttons
	{
		Left = 0,
		Right
	};

protected:
	string GetKeyNames() override { return "LR"; }
	bool HasCoordinates() override { return true; }

	void InternalSetStateFromInput() override
	{
		for(KeyMapping& keyMapping : _keyMappings) {
			SetPressedState(Buttons::Left, KeyManager::IsKeyPressed(keyMapping.CustomKeys[0]));
			SetPressedState(Buttons::Right, KeyManager::IsKeyPressed(keyMapping.CustomKeys[1]));
		}
		SetMovement(KeyManager::GetMouseMovement(_emu, _emu->GetSettings()->GetInputConfig().MouseSensitivity));
	}

public:
	N64Mouse(Emulator* emu, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, ControllerType::N64Mouse, port, keyMappings)
	{
	}

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	void GetDeviceInput(N64DeviceInput& input) override
	{
		MouseMovement movement = GetMovement();
		input.Type = N64DeviceType::Mouse;
		input.X = (int8_t)std::clamp<int>(movement.dx, -127, 127);
		input.Y = (int8_t)std::clamp<int>(-movement.dy, -127, 127);
		input.Buttons = (IsPressed(Buttons::Left) ? N64Buttons::MouseLeft : 0) | (IsPressed(Buttons::Right) ? N64Buttons::MouseRight : 0);
	}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "x", BaseControlDevice::DeviceXCoordButtonId, true },
			{ "y", BaseControlDevice::DeviceYCoordButtonId, true },
			{ "left", Buttons::Left },
			{ "right", Buttons::Right },
		};
	}
};
