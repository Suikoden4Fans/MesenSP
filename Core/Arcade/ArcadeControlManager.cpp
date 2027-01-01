#include "pch.h"
#include "Arcade/ArcadeControlManager.h"
#include "Arcade/Input/ArcadeController.h"
#include "Arcade/Input/ArcadeSwitches.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

ArcadeControlManager::ArcadeControlManager(Emulator* emu, const ArcadeGameTable& table, const ArcadeInputSet& inputs) : BaseControlManager(emu, CpuType::ArcadeM68k), _table(table), _inputs(inputs)
{
	for(int i = 0; i < inputs.InputCount; i++) {
		const ArcadeInput& input = table.Inputs[inputs.FirstInput + i];
		_playerCount = std::max<uint8_t>(_playerCount, input.Player + 1);
		if(input.Type >= ArcadeInputType::Button1 && input.Type <= ArcadeInputType::Button6) {
			_buttonCount = std::max<uint8_t>(_buttonCount, (int)input.Type - (int)ArcadeInputType::Button1 + 1);
		}
	}
	UpdatePorts();
}

static ControllerConfig& GetPortConfig(ArcadeConfig& cfg, uint8_t port)
{
	switch(port) {
		default:
		case 0: return cfg.Port1;
		case 1: return cfg.Port2;
		case 2: return cfg.Port3;
		case 3: return cfg.Port4;
	}
}

shared_ptr<BaseControlDevice> ArcadeControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	ArcadeConfig& cfg = _emu->GetSettings()->GetArcadeConfig();
	switch(type) {
		case ControllerType::ArcadeController: return shared_ptr<BaseControlDevice>(new ArcadeController(_emu, port, GetPortConfig(cfg, port).Keys, _buttonCount));
		case ControllerType::ArcadeSwitches: return shared_ptr<BaseControlDevice>(new ArcadeSwitches(_emu, cfg.Switches.Keys));
		default: return nullptr;
	}
}

void ArcadeControlManager::UpdateControlDevices()
{
	ArcadeConfig cfg = _emu->GetSettings()->GetArcadeConfig();
	if(_emu->GetSettings()->IsEqual(_prevConfig, cfg) && _controlDevices.size() > 0) {
		//Do nothing if configuration is unchanged
		return;
	}

	auto lock = _deviceLock.AcquireSafe();
	ClearDevices();
	for(uint8_t i = 0; i < MaxPlayers; i++) {
		_controllers[i] = nullptr;
		if(i < _playerCount) {
			shared_ptr<BaseControlDevice> device = CreateControllerDevice(GetPortConfig(cfg, i).Type, i);
			if(device) {
				_controllers[i] = (ArcadeController*)device.get();
				RegisterControlDevice(device);
			}
		}
	}

	shared_ptr<BaseControlDevice> switches = CreateControllerDevice(ControllerType::ArcadeSwitches, 0);
	_switches = (ArcadeSwitches*)switches.get();
	RegisterControlDevice(switches);
	_prevConfig = cfg;
}

void ArcadeControlManager::UpdateInputState()
{
	BaseControlManager::UpdateInputState();

	for(int i = 0; i < 2; i++) {
		if(_controllers[i]) {
			if(_controllers[i]->IsPressed(ArcadeController::TurnLeft)) {
				_dials[i] -= 20;
			}
			if(_controllers[i]->IsPressed(ArcadeController::TurnRight)) {
				_dials[i] += 20;
			}
		}
	}

	if(_controllers[0]) {
		bool left = _controllers[0]->IsPressed(ArcadeController::Left);
		bool right = _controllers[0]->IsPressed(ArcadeController::Right);
		if((left || right) && !_handleMoved) {
			_handle += right ? 1 : -1;
		}
		_handleMoved = left || right;
	}

	UpdatePorts();
}

void ArcadeControlManager::UpdatePorts()
{
	static constexpr ArcadeController::Buttons buttons[] = {
		ArcadeController::Up,
		ArcadeController::Down,
		ArcadeController::Left,
		ArcadeController::Right,
		ArcadeController::Button1,
		ArcadeController::Button2,
		ArcadeController::Button3,
		ArcadeController::Button4,
		ArcadeController::Button5,
		ArcadeController::Button6,
		ArcadeController::Start,
		ArcadeController::Coin,
		ArcadeController::Coin //Select
	};

	memcpy(_ports, _inputs.Defaults, sizeof(_ports));

	//The switches that the player changed (Game -> Settings)
	uint32_t dipSwitches = _emu->GetSettings()->GetGameConfig().DipSwitches;
	if(dipSwitches & SwitchesAreSet) {
		for(int i = 0; i < 3; i++) {
			_ports[(int)ArcadePort::DswA + i] = (dipSwitches >> (i * 8)) & 0xFF;
		}
	}

	for(int i = 0; i < _inputs.InputCount; i++) {
		const ArcadeInput& input = _table.Inputs[_inputs.FirstInput + i];
		bool pressed = false;
		switch(input.Type) {
			case ArcadeInputType::ServiceCoin: pressed = _switches && _switches->IsPressed(ArcadeSwitches::ServiceCoin); break;
			case ArcadeInputType::Test: pressed = _switches && _switches->IsPressed(ArcadeSwitches::Test); break;

			case ArcadeInputType::Handle: {
				static constexpr uint8_t positions[4] = { 0, 1, 3, 2 };
				_ports[(int)input.Port] |= positions[_handle & 0x03];
				break;
			}

			default: {
				ArcadeController* controller = input.Player < MaxPlayers ? _controllers[input.Player] : nullptr;
				pressed = controller && controller->IsPressed(buttons[(int)input.Type]);
				break;
			}
		}

		if(pressed) {
			//Most of the bits are 1 when nothing is pressed
			_ports[(int)input.Port] ^= input.Mask;
		}
	}
}

void ArcadeControlManager::Serialize(Serializer& s)
{
	BaseControlManager::Serialize(s);
	if(!s.IsSaving()) {
		UpdateControlDevices();
	}

	for(uint8_t i = 0; i < _controlDevices.size(); i++) {
		SVI(_controlDevices[i]);
	}
	SVArray(_ports, ArcadeInputSet::PortCount);
	SVArray(_dials, 2);
	SV(_handle);
	SV(_handleMoved);
}
