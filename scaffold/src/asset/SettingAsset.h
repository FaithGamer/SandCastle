#pragma once
#include "npch.h"

struct SettingAsset
{
	PointableComponent
	Sprite* menuIdle = nullptr;
	Sprite* menuHover = nullptr;
	Sprite* iconEnabled[4] = {};
	Sprite* iconDisabled[4] = {};
	Animation* plusIdle = nullptr;
	Animation* plusHover = nullptr;
	Animation* plusPressed = nullptr;
	Animation* plusDisabled = nullptr;
	Animation* minusIdle = nullptr;
	Animation* minusHover = nullptr;
	Animation* minusPressed = nullptr;
	Animation* minusDisabled = nullptr;
};
