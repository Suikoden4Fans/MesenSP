#include "pch.h"
#include "N64/N64ControlManager.h"
#include "N64/Input/IN64Device.h"
#include "N64/Input/N64Controller.h"
#include "N64/Input/N64Mouse.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

static ControllerConfig& GetPortConfig(N64Config& cfg, uint8_t port)
{
	switch(port) {
		default:
		case 0: return cfg.Port1;
		case 1: return cfg.Port2;
		case 2: return cfg.Port3;
		case 3: return cfg.Port4;
	}
}

N64ControlManager::N64ControlManager(Emulator* emu) : BaseControlManager(emu, CpuType::N64)
{
}

shared_ptr<BaseControlDevice> N64ControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	KeyMappingSet& keys = GetPortConfig(_emu->GetSettings()->GetN64Config(), port).Keys;
	switch(type) {
		case ControllerType::N64Controller: return shared_ptr<BaseControlDevice>(new N64Controller(_emu, port, keys));
		case ControllerType::N64Mouse: return shared_ptr<BaseControlDevice>(new N64Mouse(_emu, port, keys));
		default: return nullptr;
	}
}

void N64ControlManager::UpdateControlDevices()
{
	N64Config cfg = _emu->GetSettings()->GetN64Config();
	if(_emu->GetSettings()->IsEqual(_prevConfig, cfg) && _controlDevices.size() > 0) {
		//Do nothing if configuration is unchanged
		return;
	}

	auto lock = _deviceLock.AcquireSafe();
	ClearDevices();
	for(uint8_t i = 0; i < N64Input::DeviceCount; i++) {
		shared_ptr<BaseControlDevice> device = CreateControllerDevice(GetPortConfig(cfg, i).Type, i);
		if(device) {
			RegisterControlDevice(device);
		}
	}
	_prevConfig = cfg;
}

static N64PakType GetPakType(N64ConfigAccessory accessory, uint8_t port, const N64RomInfo& romInfo)
{
	switch(accessory) {
		case N64ConfigAccessory::None: return N64PakType::None;
		case N64ConfigAccessory::ControllerPak: return N64PakType::ControllerPak;
		case N64ConfigAccessory::RumblePak: return N64PakType::RumblePak;
		default: break;
	}

	//Only one of them can be in a controller: the first player needs the Controller Pak to save when the game uses it
	if(romInfo.UsesControllerPak && (port == 0 || !romInfo.UsesRumblePak)) {
		return N64PakType::ControllerPak;
	}
	return romInfo.UsesRumblePak ? N64PakType::RumblePak : N64PakType::None;
}

void N64ControlManager::GetInput(N64Input& input, const N64RomInfo& romInfo)
{
	N64Config& cfg = _emu->GetSettings()->GetN64Config();
	const N64ConfigAccessory accessories[] = { cfg.Accessory1, cfg.Accessory2, cfg.Accessory3, cfg.Accessory4 };
	for(shared_ptr<BaseControlDevice>& device : _controlDevices) {
		IN64Device* n64Device = dynamic_cast<IN64Device*>(device.get());
		if(n64Device) {
			uint8_t port = device->GetPort();
			N64DeviceInput& deviceInput = input.Devices[port];
			n64Device->GetDeviceInput(deviceInput);
			if(deviceInput.Type == N64DeviceType::Controller) {
				deviceInput.Pak = GetPakType(accessories[port], port, romInfo);
			}
		}
	}
}

void N64ControlManager::Serialize(Serializer& s)
{
	BaseControlManager::Serialize(s);
	if(!s.IsSaving()) {
		UpdateControlDevices();
	}
	for(uint8_t i = 0; i < _controlDevices.size(); i++) {
		SVI(_controlDevices[i]);
	}
}
