#pragma once
#include "pch.h"
#include "N64/Input/IN64Device.h"
#include "Shared/AnalogKey.h"
#include "Shared/BaseControlDevice.h"

class Emulator;

class N64Controller : public BaseControlDevice, public IN64Device
{
public:
	enum Buttons
	{
		Up = 0,
		Down,
		Left,
		Right,
		Start,
		Z,
		L,
		R,
		A,
		B,
		CUp,
		CDown,
		CLeft,
		CRight,
		ButtonCount
	};

	//Position of the stick: about -85 to 85, left and down are negative
	enum AnalogInput
	{
		StickX = 0,
		StickY,
		AnalogCount
	};

	//Order of the keys in KeyMapping::CustomKeys (see N64KeyMapping in UI/Config/N64ControllerConfig.cs)
	enum CustomKeys
	{
		KeyZ = 0,
		KeyC, //Up, down, left, right
		KeyStick = KeyC + 4, //Up, down, left, right
		CustomKeyCount = KeyStick + 4
	};

private:
	struct AnalogKeys
	{
		AnalogKey Stick[4];
	};

	uint32_t _turboSpeed = 0;
	vector<AnalogKeys> _analogKeys;

protected:
	string GetKeyNames() override;
	void InternalSetStateFromInput() override;

public:
	N64Controller(Emulator* emu, uint8_t port, KeyMappingSet keyMappings);

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	int GetAnalogValue(AnalogInput input);
	void SetAnalogValue(AnalogInput input, int value);

	//x and y: -1 to 1. The stick of the console is in a frame with 8 corners.
	static void GetStickPosition(double x, double y, int& stickX, int& stickY);

	void SetTextState(string state) override;
	string GetTextState() override;

	void GetDeviceInput(N64DeviceInput& input) override;

	void InternalDrawController(InputHud& hud) override;
	vector<DeviceButtonName> GetKeyNameAssociations() override;
};
