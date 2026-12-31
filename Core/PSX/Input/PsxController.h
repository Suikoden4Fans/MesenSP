#pragma once
#include "pch.h"
#include "PSX/Input/IPsxDevice.h"
#include "Shared/AnalogKey.h"
#include "Shared/BaseControlDevice.h"

class Emulator;

//Digital controller, DualShock (2 sticks and vibration) and neGcon (the two halves are turned, 3 buttons know how much they are pressed)
class PsxController : public BaseControlDevice, public IPsxDevice
{
public:
	enum Buttons
	{
		Up = 0,
		Down,
		Left,
		Right,
		Start,
		Select,
		Cross, //neGcon: I
		Circle, //neGcon: A
		Square, //neGcon: II
		Triangle, //neGcon: B
		L1,
		R1,
		L2,
		R2,
		L3,
		R3,
		Analog, //DualShock: turns the sticks on and off
		ButtonCount
	};

	//-127 to 127, left and up are negative. neGcon: the first one is how much the controller is turned.
	enum AnalogInput
	{
		LeftX = 0,
		LeftY,
		RightX,
		RightY,
		//neGcon: 0 to 255
		PressureI = 1,
		PressureII,
		PressureL,
		AnalogCount
	};

	//Order of the keys in KeyMapping::CustomKeys (see PsxKeyMapping in UI/Config/PsxControllerConfig.cs)
	enum CustomKeys
	{
		KeyL2 = 0,
		KeyR2,
		KeyL3,
		KeyR3,
		KeyAnalog,
		KeySticks, //Left stick: up, down, left, right. Right stick: the same
		CustomKeyCount = KeySticks + 8
	};

private:
	struct AnalogKeys
	{
		AnalogKey Sticks[8];
		AnalogKey L2;
		AnalogKey R2;
		AnalogKey L1;
	};

	uint32_t _turboSpeed = 0;
	vector<AnalogKeys> _analogKeys;

	bool HasSticks() { return _type == ControllerType::PsxDualShock; }
	bool IsNeGcon() { return _type == ControllerType::PsxNeGcon; }

protected:
	string GetKeyNames() override;
	void InternalSetStateFromInput() override;

public:
	PsxController(Emulator* emu, ControllerType type, uint8_t port, KeyMappingSet keyMappings);

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	int GetAnalogValue(AnalogInput input);
	void SetAnalogValue(AnalogInput input, int value);

	void SetTextState(string state) override;
	string GetTextState() override;

	void GetDeviceInput(PsxDeviceInput& input) override;

	void InternalDrawController(InputHud& hud) override;
	vector<DeviceButtonName> GetKeyNameAssociations() override;
};
