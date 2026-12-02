#pragma once
#include "npch.h"

struct SettingData;
struct SettingAsset;

// Audio volumes, fullscreen and the FPS cap, saved to Roaming settings/settings.json.
// The settings menu opens when the top-right icon is hovered.
class SettingSys : public GameSys<SettingData, SettingAsset>
{
public:
	void SetVolume(int channel, float v);
	float GetVolume(int channel) const;
	void SaveSettings();
	void LoadSettings();

	// ── UI: SettingSysUi.cpp ──
	void CreateMenuUI();
	void DestroyMenuUI();
	void CreateSettingsUI();
	void DestroySettingsUI();

private:
	void LoadAssets() override;
	void LinkCallbacks() override;
	void OnStart() override;
	// Every frame in every state: holds the frame to the FPS cap.
	void Update() override;

	void OnRunStart();
	void OnRunEnd();
	void OnRunUpdate();

	void ApplyVolumes();
	void ApplyVolume(int channel);
	void ApplyFullscreen();
	void StepVolume(int channel, int delta);
	void StepFpsCap(int dir);

	void OnVolumePress(UiElem* sig);
	void OnVolumeRelease(UiElem* sig);
	void OnIconClick(UiElem* sig);
	void OnCloseClick(UiElem* sig);
	void OnFullscreenToggle(UiCheckbox* cb);
	void OnFpsMinus(UiElem* sig);
	void OnFpsPlus(UiElem* sig);

	Sprite* IconSpriteFor(int channel) const;
	static const char* ChannelName(int c);
	static const char* ChannelAudioName(int c);

	// ── UI: SettingSysUi.cpp ──
	bool IsHovered();
	void OnMenuHover(UiElem* sig);
	void OnMenuUnhover(UiElem* sig);
	void RefreshRow(int channel);
	void RefreshIcon(int channel);
	void RefreshFpsRow();
	String FpsLabel() const;
};
