#pragma once
#include "pch.h"
#include "AresN64/Interface/N64Core.h"
#include "Shared/BaseControlManager.h"
#include "Shared/SettingTypes.h"

class Emulator;

class N64ControlManager final : public BaseControlManager
{
private:
	N64Config _prevConfig = {};

public:
	N64ControlManager(Emulator* emu);

	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
	void UpdateControlDevices() override;

	void GetInput(N64Input& input, const N64RomInfo& romInfo);

	void Serialize(Serializer& s) override;
};
