#include "npch.h"
#include "SettingSys.h"
#include "SettingSysShared.h"
#include "SettingData.h"
#include "SettingAsset.h"
#include "SettingsBtnTag.h"
#include "SettingsIconTag.h"
#include "GameState.h"
#include <filesystem>
#include <thread>

static constexpr float kVolumeStep = 0.1f;
static constexpr float kVolumeHoldInitial = 0.4f;
static constexpr float kVolumeHoldRepeat = 0.08f;
// Sleep until this close to the frame's end, then spin: covers the OS sleep jitter.
static constexpr float kFpsSpinMargin = 0.002f;

void SettingSys::LoadAssets()
{
	CreateAssets();
	_a->menuIdle = Assets::Get<Sprite>("settings.png_0_0");
	_a->menuHover = Assets::Get<Sprite>("settings.png_0_1");
	for (int i = 0; i < SettingData::Count; i++)
	{
		String row = std::to_string(i + 1);
		_a->iconEnabled[i] = Assets::Get<Sprite>("settings.png_" + row + "_0");
		_a->iconDisabled[i] = Assets::Get<Sprite>("settings.png_" + row + "_1");
	}
	_a->iconEnabled[SettingData::Ambience] = Assets::Get<Sprite>("settings.png_12_0");
	_a->iconDisabled[SettingData::Ambience] = Assets::Get<Sprite>("settings.png_12_1");
	_a->plusIdle = Assets::Get<Animation>("settings_plus_idle.anim");
	_a->plusHover = Assets::Get<Animation>("settings_plus_hover.anim");
	_a->plusPressed = Assets::Get<Animation>("settings_plus_pressed.anim");
	_a->plusDisabled = Assets::Get<Animation>("settings_plus_disabled.anim");
	_a->minusIdle = Assets::Get<Animation>("settings_minus_idle.anim");
	_a->minusHover = Assets::Get<Animation>("settings_minus_hover.anim");
	_a->minusPressed = Assets::Get<Animation>("settings_minus_pressed.anim");
	_a->minusDisabled = Assets::Get<Animation>("settings_minus_disabled.anim");
}

void SettingSys::LinkCallbacks()
{
	PushEnter(GameState::Run, &SettingSys::OnRunStart);
	PushExit(GameState::Run, &SettingSys::OnRunEnd);
	PushUpdate(GameState::Run, &SettingSys::OnRunUpdate);
}

void SettingSys::OnStart()
{
	// App-wide Data, not SetScope: settings live across every state and are needed before the first one.
	CreateData();
	_d->saveFilePath = Roaming("settings/settings.json");
	LoadSettings();
	ApplyVolumes();
	ApplyFullscreen();
	CreateMenuUI();
}

void SettingSys::OnRunStart()
{
}

void SettingSys::OnRunEnd()
{
}

void SettingSys::OnRunUpdate()
{
	if (!_d->heldBtn)
		return;
	if (_d->heldBtn->GetState() != UiElem::State::Pressed)
	{
		_d->heldBtn = nullptr;
		return;
	}
	float dt = Time::Delta();
	_d->heldElapsed += dt;
	if (_d->heldElapsed < kVolumeHoldInitial)
		return;
	_d->heldRepeatTimer += dt;
	while (_d->heldRepeatTimer >= kVolumeHoldRepeat)
	{
		_d->heldRepeatTimer -= kVolumeHoldRepeat;
		StepVolume(_d->heldChannel, _d->heldDelta);
	}
}

void SettingSys::Update()
{
	if (_d == nullptr || _d->fpsCap <= 0)
	{
		if (_d) _d->fpsFrameClock.Restart();
		return;
	}
	const float target = 1.f / (float)_d->fpsCap;
	float remain = target - (float)_d->fpsFrameClock.GetElapsed();
	if (remain > kFpsSpinMargin)
	{
		std::this_thread::sleep_for(std::chrono::microseconds((int64_t)((remain - kFpsSpinMargin) * 1e6f)));
	}
	while ((float)_d->fpsFrameClock.GetElapsed() < target)
	{
		std::this_thread::yield();
	}
	_d->fpsFrameClock.Restart();
}

float SettingSys::GetVolume(int channel) const
{
	if (channel < 0 || channel >= SettingData::Count)
		return 0.f;
	return _d->volumes[channel];
}

void SettingSys::SetVolume(int channel, float v)
{
	if (channel < 0 || channel >= SettingData::Count)
		return;
	v = Math::Clamp(v, 0.f, 1.f);
	_d->volumes[channel] = v;
	ApplyVolume(channel);
	SaveSettings();
}

void SettingSys::ApplyVolumes()
{
	for (int i = 0; i < SettingData::Count; i++)
		ApplyVolume(i);
}

void SettingSys::ApplyVolume(int channel)
{
	const char* ch = ChannelAudioName(channel);
	if (ch && *ch)
	{
		float v = _d->muted[channel] ? 0.f : _d->volumes[channel];
		Audio::SetChannelVolume(ch, v);
	}
}

void SettingSys::ApplyFullscreen()
{
	Window::SetFullScreen(_d->fullscreen);
}

void SettingSys::StepVolume(int channel, int delta)
{
	float next = Math::Clamp(_d->volumes[channel] + delta * kVolumeStep, 0.f, 1.f);
	if (next == _d->volumes[channel])
		return;
	SetVolume(channel, next);
	RefreshRow(channel);
}

void SettingSys::StepFpsCap(int dir)
{
	int idx = FpsPresetIndex(_d->fpsCap);
	idx = std::clamp(idx + dir, 0, kFpsPresetCount - 1);
	int next = kFpsPresets[idx];
	if (next == _d->fpsCap)
		return;
	_d->fpsCap = next;
	_d->fpsFrameClock.Restart();
	SaveSettings();
	RefreshFpsRow();
}

void SettingSys::OnVolumePress(UiElem* sig)
{
	auto data = sig->GetData();
	if (!data.Valid())
		return;
	auto tag = data.Get<SettingsBtnTag>();
	if (!tag)
		return;
	StepVolume(tag->channel, tag->delta);
	_d->heldBtn = static_cast<UiAnimBtn*>(sig);
	_d->heldChannel = tag->channel;
	_d->heldDelta = tag->delta;
	_d->heldElapsed = 0.f;
	_d->heldRepeatTimer = 0.f;
}

void SettingSys::OnVolumeRelease(UiElem* sig)
{
	if (_d->heldBtn == sig)
		_d->heldBtn = nullptr;
}

void SettingSys::OnIconClick(UiElem* sig)
{
	auto data = sig->GetData();
	if (!data.Valid())
		return;
	auto tag = data.Get<SettingsIconTag>();
	if (!tag)
		return;
	int c = tag->channel;
	_d->muted[c] = !_d->muted[c];
	ApplyVolume(c);
	SaveSettings();
	RefreshIcon(c);
}

void SettingSys::OnCloseClick(UiElem* sig)
{
	Engine::Stop();
}

void SettingSys::OnFullscreenToggle(UiCheckbox* cb)
{
	_d->fullscreen = cb->IsChecked();
	ApplyFullscreen();
	SaveSettings();
}

void SettingSys::OnFpsMinus(UiElem* sig)
{
	StepFpsCap(-1);
}

void SettingSys::OnFpsPlus(UiElem* sig)
{
	StepFpsCap(+1);
}

void SettingSys::SaveSettings()
{
	Serialized data;
	for (int i = 0; i < SettingData::Count; i++)
	{
		String name = ChannelName(i);
		data[name] = _d->volumes[i];
		data[name + "_muted"] = _d->muted[i];
	}
	data["fullscreen"] = _d->fullscreen;
	data["fpsCap"] = _d->fpsCap;
	std::filesystem::create_directories(
		std::filesystem::path(_d->saveFilePath).parent_path());
	data.WriteOnDisk(_d->saveFilePath);
}

void SettingSys::LoadSettings()
{
	if (!std::filesystem::exists(_d->saveFilePath))
		return;
	Serialized data(_d->saveFilePath);
	if (data.HadLoadError())
		return;

	for (int i = 0; i < SettingData::Count; i++)
	{
		String key = ChannelName(i);
		if (data.HaveField(key))
			_d->volumes[i] = (float)data.GetFloat(key);
		String mkey = key + "_muted";
		if (data.HaveField(mkey))
			_d->muted[i] = data.GetBool(mkey);
	}
	if (data.HaveField("fullscreen"))
		_d->fullscreen = data.GetBool("fullscreen");
	if (data.HaveField("fpsCap"))
		_d->fpsCap = (int)data.GetInt("fpsCap");
}

Sprite* SettingSys::IconSpriteFor(int channel) const
{
	return _d->muted[channel] ? _a->iconDisabled[channel] : _a->iconEnabled[channel];
}

const char* SettingSys::ChannelName(int c)
{
	switch (c)
	{
	case SettingData::Music:         return "music";
	case SettingData::SFX:           return "sfx";
	case SettingData::Notifications: return "notifications";
	case SettingData::Ambience:      return "ambience";
	}
	return "";
}

const char* SettingSys::ChannelAudioName(int c)
{
	switch (c)
	{
	case SettingData::Music:         return "Music";
	case SettingData::SFX:           return "SFX";
	case SettingData::Notifications: return "Notifications";
	case SettingData::Ambience:      return "Ambience";
	}
	return "";
}
