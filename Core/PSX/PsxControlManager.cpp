#include "pch.h"
#include "PSX/PsxControlManager.h"
#include "PSX/Input/IPsxDevice.h"
#include "PSX/Input/PsxController.h"
#include "PSX/Input/PsxLightGun.h"
#include "PSX/Input/PsxMouse.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

PsxControlManager::PsxControlManager(Emulator* emu) : BaseControlManager(emu, CpuType::Psx)
{
}

shared_ptr<BaseControlDevice> PsxControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	PsxConfig& cfg = _emu->GetSettings()->GetPsxConfig();
	KeyMappingSet& keys = port == 0 ? cfg.Port1.Keys : cfg.Port2.Keys;
	switch(type) {
		case ControllerType::PsxController:
		case ControllerType::PsxDualShock:
		case ControllerType::PsxNeGcon: return shared_ptr<BaseControlDevice>(new PsxController(_emu, type, port, keys));
		case ControllerType::PsxMouse: return shared_ptr<BaseControlDevice>(new PsxMouse(_emu, port, keys));
		case ControllerType::PsxGunCon:
		case ControllerType::PsxJustifier: return shared_ptr<BaseControlDevice>(new PsxLightGun(_emu, type, port, keys));
		default: return nullptr;
	}
}

void PsxControlManager::UpdateControlDevices()
{
	PsxConfig cfg = _emu->GetSettings()->GetPsxConfig();
	if(_emu->GetSettings()->IsEqual(_prevConfig, cfg) && _controlDevices.size() > 0) {
		//Do nothing if configuration is unchanged
		return;
	}

	auto lock = _deviceLock.AcquireSafe();
	ClearDevices();
	for(uint8_t i = 0; i < PsxInput::DeviceCount; i++) {
		shared_ptr<BaseControlDevice> device = CreateControllerDevice(i == 0 ? cfg.Port1.Type : cfg.Port2.Type, i);
		if(device) {
			RegisterControlDevice(device);
		}
	}
	_prevConfig = cfg;
}

void PsxControlManager::GetInput(PsxInput& input, FrameInfo pictureSize)
{
	for(shared_ptr<BaseControlDevice>& device : _controlDevices) {
		IPsxDevice* psxDevice = dynamic_cast<IPsxDevice*>(device.get());
		if(psxDevice) {
			PsxDeviceInput& deviceInput = input.Devices[device->GetPort()];
			deviceInput.PictureWidth = std::max<uint32_t>(1, pictureSize.Width);
			deviceInput.PictureHeight = std::max<uint32_t>(1, pictureSize.Height);
			psxDevice->GetDeviceInput(deviceInput);
		}
	}
}

void PsxControlManager::Serialize(Serializer& s)
{
	BaseControlManager::Serialize(s);
	if(!s.IsSaving()) {
		UpdateControlDevices();
	}
	for(uint8_t i = 0; i < _controlDevices.size(); i++) {
		SVI(_controlDevices[i]);
	}
}
