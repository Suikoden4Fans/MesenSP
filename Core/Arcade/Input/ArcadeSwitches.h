#pragma once
#include "pch.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"

//Buttons inside of the machine, for its owner
class ArcadeSwitches : public BaseControlDevice
{
public:
	enum Buttons
	{
		ServiceCoin = 0, //A free credit
		Test //Opens the board's own menu (tests and settings)
	};

protected:
	string GetKeyNames() override
	{
		return "VT";
	}

	void InternalSetStateFromInput() override
	{
		for(KeyMapping& keyMapping : _keyMappings) {
			//Same order as ArcadeSwitchButtons in UI/Config/ArcadeControllerConfig.cs
			SetPressedState(Buttons::ServiceCoin, keyMapping.CustomKeys[0]);
			SetPressedState(Buttons::Test, keyMapping.CustomKeys[1]);
		}
	}

public:
	ArcadeSwitches(Emulator* emu, KeyMappingSet keyMappings) : BaseControlDevice(emu, ControllerType::ArcadeSwitches, BaseControlDevice::MapperInputPort, keyMappings)
	{
	}

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "serviceCoin", Buttons::ServiceCoin },
			{ "test", Buttons::Test },
		};
	}
};
