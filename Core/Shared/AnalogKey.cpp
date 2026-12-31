#include "pch.h"
#include "Shared/AnalogKey.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/KeyManager.h"

//The settings have a key for each direction: finds the axis of the gamepad that this direction is a part of
AnalogKey::AnalogKey(uint16_t key)
{
	struct AxisDirection
	{
		const char* Direction;
		const char* Axis;
		int Sign;
	};

	static constexpr AxisDirection directions[] = {
		//XInput
		{ " LT Up", " LT Y", 1 },
		{ " LT Down", " LT Y", -1 },
		{ " LT Left", " LT X", -1 },
		{ " LT Right", " LT X", 1 },
		{ " RT Up", " RT Y", 1 },
		{ " RT Down", " RT Y", -1 },
		{ " RT Left", " RT X", -1 },
		{ " RT Right", " RT X", 1 },
		{ " L2", " AL", 0 },
		{ " R2", " AR", 0 },
		//DirectInput
		{ " Y+", " Y", -1 },
		{ " Y-", " Y", 1 },
		{ " X-", " X", -1 },
		{ " X+", " X", 1 },
		{ " Y2+", " Y2", -1 },
		{ " Y2-", " Y2", 1 },
		{ " X2-", " X2", -1 },
		{ " X2+", " X2", 1 },
		{ " Z+", " Z", -1 },
		{ " Z-", " Z", 1 },
		{ " Z2+", " Z2", -1 },
		{ " Z2-", " Z2", 1 },
	};

	_key = key;
	string name = key ? KeyManager::GetKeyName(key) : "";
	size_t position = name.find(' ');
	if(position != string::npos) {
		for(const AxisDirection& direction : directions) {
			if(name.compare(position, string::npos, direction.Direction) == 0) {
				_axisKey = KeyManager::GetKeyCode(name.substr(0, position) + direction.Axis);
				_sign = direction.Sign;
				break;
			}
		}
	}
}

double AnalogKey::GetPosition(Emulator* emu) const
{
	if(_axisKey != 0) {
		optional<int16_t> position = KeyManager::GetAxisPosition(_axisKey);
		if(position.has_value()) {
			if(_sign == 0) {
				return std::clamp(position.value() / 255.0, 0.0, 1.0);
			}
			//Sticks are never exactly in the middle
			double deadZone = 0.12 * emu->GetSettings()->GetControllerDeadzoneRatio();
			return std::clamp((position.value() * _sign / 32767.0 - deadZone) / (1 - deadZone), 0.0, 1.0);
		}
	}
	return KeyManager::IsKeyPressed(_key) ? 1 : 0;
}
