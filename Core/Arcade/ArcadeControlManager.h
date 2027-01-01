#pragma once
#include "pch.h"
#include "Arcade/ArcadeGameList.h"
#include "Shared/BaseControlManager.h"
#include "Shared/SettingTypes.h"

class ArcadeController;
class ArcadeSwitches;

//The controls and the switches of the board, as the game sees them (see ArcadeInputSet)
class ArcadeControlManager final : public BaseControlManager
{
private:
	static constexpr int MaxPlayers = 4;
	static constexpr uint32_t SwitchesAreSet = 0x80000000;

	const ArcadeGameTable& _table;
	const ArcadeInputSet& _inputs;
	uint8_t _playerCount = 0;
	uint8_t _buttonCount = 0;

	ArcadeConfig _prevConfig = {};
	ArcadeController* _controllers[MaxPlayers] = {};
	ArcadeSwitches* _switches = nullptr;

	uint16_t _ports[ArcadeInputSet::PortCount] = {};
	uint16_t _dials[2] = {};
	uint8_t _handle = 0;
	bool _handleMoved = false;

	void UpdatePorts();

public:
	ArcadeControlManager(Emulator* emu, const ArcadeGameTable& table, const ArcadeInputSet& inputs);

	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
	void UpdateControlDevices() override;
	void UpdateInputState() override;

	uint16_t ReadPort(ArcadePort port)
	{
		if(port <= ArcadePort::In3) {
			SetInputReadFlag();
		}
		return _ports[(int)port];
	}

	//Forgotten Worlds: the dial turns the player
	uint16_t GetDialPosition(int player) { return _dials[player & 0x01]; }

	void Serialize(Serializer& s) override;
};
