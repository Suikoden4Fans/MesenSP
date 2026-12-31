#pragma once
#include "MednafenPsx/Interface/PsxCore.h"

class IPsxDevice
{
public:
	virtual ~IPsxDevice() = default;

	//input: the size of the picture is already set
	virtual void GetDeviceInput(PsxDeviceInput& input) = 0;
};
