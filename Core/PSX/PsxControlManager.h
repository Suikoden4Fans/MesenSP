#pragma once
#include "pch.h"
#include "MednafenPsx/Interface/PsxCore.h"
#include "Shared/BaseControlManager.h"
#include "Shared/SettingTypes.h"

class Emulator;

class PsxControlManager final : public BaseControlManager
{
private:
	PsxConfig _prevConfig = {};

public:
	PsxControlManager(Emulator* emu);

	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
	void UpdateControlDevices() override;

	void GetInput(PsxInput& input, FrameInfo pictureSize);

	void Serialize(Serializer& s) override;
};
