#pragma once
#include "pch.h"
#include "PSX/Input/IPsxDevice.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"
#include "Shared/InputHud.h"
#include "Shared/KeyManager.h"

//GunCon (G-Con 45, Namco) and Justifier (Konami): the games only work with one of the two. They point to the place of the mouse.
//Shooting outside of the picture reloads in most games: the mouse can be outside of the picture, or the second key can be used.
class PsxLightGun : public BaseControlDevice, public IPsxDevice
{
public:
	enum Buttons
	{
		Trigger = 0,
		A, //Justifier: the button at the back
		B, //Justifier: Start
		Reload
	};

protected:
	string GetKeyNames() override { return "TABR"; }
	bool HasCoordinates() override { return true; }

	void InternalSetStateFromInput() override
	{
		for(KeyMapping& keyMapping : _keyMappings) {
			SetPressedState(Buttons::Trigger, KeyManager::IsKeyPressed(keyMapping.CustomKeys[0]));
			SetPressedState(Buttons::Reload, KeyManager::IsKeyPressed(keyMapping.CustomKeys[1]));
			SetPressedState(Buttons::A, KeyManager::IsKeyPressed(keyMapping.CustomKeys[2]));
			SetPressedState(Buttons::B, KeyManager::IsKeyPressed(keyMapping.CustomKeys[3]));
		}
		SetCoordinates(KeyManager::GetMousePosition());
	}

public:
	PsxLightGun(Emulator* emu, ControllerType type, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, type, port, keyMappings)
	{
	}

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	void GetDeviceInput(PsxDeviceInput& input) override
	{
		MousePosition pos = GetCoordinates();
		bool isInside = pos.X >= 0 && pos.Y >= 0 && pos.X < input.PictureWidth && pos.Y < input.PictureHeight;
		input.Type = _type == ControllerType::PsxJustifier ? PsxDeviceType::Justifier : PsxDeviceType::GunCon;
		input.X = pos.X;
		input.Y = pos.Y;
		input.Offscreen = !isInside || IsPressed(Buttons::Reload);
		input.Buttons = (IsPressed(Buttons::Trigger) || IsPressed(Buttons::Reload) ? PsxButtons::Trigger : 0) | (IsPressed(Buttons::A) ? PsxButtons::GunA : 0) | (IsPressed(Buttons::B) ? PsxButtons::GunB : 0);
	}

	void InternalDrawController(InputHud& hud) override
	{
		hud.DrawOutline(14, 14);
		hud.DrawButton(1, 1, 3, 5, IsPressed(Buttons::Trigger) || IsPressed(Buttons::Reload));
		hud.DrawButton(5, 1, 2, 4, IsPressed(Buttons::A));
		hud.DrawButton(8, 1, 2, 4, IsPressed(Buttons::B));
		hud.DrawMousePosition(GetCoordinates());
	}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "x", BaseControlDevice::DeviceXCoordButtonId, true },
			{ "y", BaseControlDevice::DeviceYCoordButtonId, true },
			{ "trigger", Buttons::Trigger },
			{ "a", Buttons::A },
			{ "b", Buttons::B },
			{ "reload", Buttons::Reload },
		};
	}
};
