#pragma once
#include "AresN64/Interface/N64Core.h"

class IN64Device
{
public:
	virtual ~IN64Device() = default;

	virtual void GetDeviceInput(N64DeviceInput& input) = 0;
};
