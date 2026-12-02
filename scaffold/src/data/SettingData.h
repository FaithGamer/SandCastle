#pragma once
#include "npch.h"

// App-scoped: created in SettingSys::OnStart, never deleted.
struct SettingData
{
	PointableComponent
	enum Channel
	{
		Music = 0,
		SFX,
		Notifications,
		Ambience,
		Count
	};
	float volumes[Count] = { 0.5f, 0.5f, 0.5f, 0.5f };
	bool muted[Count] = { false, false, false, false };
	bool fullscreen = false;
	// 0 = unlimited.
	int fpsCap = 240;
	Clock fpsFrameClock;
	String saveFilePath;

	UiAnimBtn* heldBtn = nullptr;
	int heldChannel = 0;
	int heldDelta = 0;
	float heldElapsed = 0.f;
	float heldRepeatTimer = 0.f;

	UiCanvas* menuCanvas = nullptr;
	UiImg* menuIcon = nullptr;
	UiCanvas* settingsCanvas = nullptr;
	UiImg* channelIcons[Count] = {};
	UiTxt* percentText[Count] = {};
	UiAnimBtn* plusBtn[Count] = {};
	UiAnimBtn* minusBtn[Count] = {};
	UiTxt* fpsText = nullptr;
	UiAnimBtn* fpsMinusBtn = nullptr;
	UiAnimBtn* fpsPlusBtn = nullptr;
};
