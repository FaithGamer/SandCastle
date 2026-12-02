#include "npch.h"
#include "SettingSys.h"
#include "SettingSysShared.h"
#include "SettingData.h"
#include "SettingAsset.h"
#include "SettingsBtnTag.h"
#include "SettingsIconTag.h"

void SettingSys::CreateMenuUI()
{
	DestroyMenuUI();
	Ui::Context("default");
	Ui::SetCanvasLayoutDir(LayoutDir::LeftRight);
	Ui::SetRootAnchor(CanvasAnchor::TopRight);
	Ui::SetCanvasPadding(0);
	_d->menuCanvas = Ui::Begin(0, false);
	_d->menuCanvas->SetPosition({ 320, 180 });
	_d->menuIcon = Ui::Image(_a->menuIdle);
	_d->menuIcon->ListenHover(&SettingSys::OnMenuHover, this);
	_d->menuIcon->ListenUnhover(&SettingSys::OnMenuUnhover, this);
	Ui::End();
}

void SettingSys::DestroyMenuUI()
{
	Ui::Destroy(_d->menuCanvas);
	_d->menuIcon = nullptr;
}

bool SettingSys::IsHovered()
{
	bool one = _d->menuCanvas->IsInside(Ui::MousePos());
	if (_d->settingsCanvas)
	{
		bool two = _d->settingsCanvas->IsInside(Ui::MousePos());
		return one || two;
	}
	return one;
}

void SettingSys::OnMenuHover(UiElem* sig)
{
	if (!IsHovered())
		return;
	if (_d->menuIcon)
		_d->menuIcon->SetSprite(_a->menuHover);
	CreateSettingsUI();
}

void SettingSys::OnMenuUnhover(UiElem* sig)
{
	if (IsHovered())
		return;
	if (_d->menuIcon)
		_d->menuIcon->SetSprite(_a->menuIdle);
	DestroySettingsUI();
}

void SettingSys::CreateSettingsUI()
{
	DestroySettingsUI();

	Ui::Context("default");
	Ui::SetRootAnchor(CanvasAnchor::TopRight);
	Ui::SetCanvasLayoutDir(LayoutDir::TopDown);
	Ui::SetCanvasLayoutAlignH(LayoutAlign::Middle);
	Ui::SetCanvasPadding(4);
	Ui::SetSpacing(2);
	Ui::SetCanvasFrame("frame_black.png");
	_d->settingsCanvas = Ui::Begin({ 200, 0 }, true);
	_d->settingsCanvas->SetPosition({ 315, 175 });
	_d->settingsCanvas->ListenUnhover(&SettingSys::OnMenuUnhover, this);

	Ui::SetCanvasPadding(0);
	Ui::Begin(0, false);
	for (int i = 0; i < SettingData::Count; i++)
	{
		Ui::SetCanvasLayoutDir(LayoutDir::LeftRight);
		Ui::SetCanvasLayoutAlignV(LayoutAlign::Middle);
		Ui::SetSpacing(0);
		Ui::Begin({ 200, 0 }, false);

		auto icon = Ui::Image(IconSpriteFor(i));
		auto iconData = Entity::Create();
		iconData.Add<SettingsIconTag>(i);
		icon->SetData(iconData);
		icon->ListenClickPressed(&SettingSys::OnIconClick, this);
		_d->channelIcons[i] = icon;

		Ui::SetAnimBtnIdle(_a->minusIdle);
		Ui::SetAnimBtnHover(_a->minusHover);
		Ui::SetAnimBtnPressed(_a->minusPressed);
		Ui::SetAnimBtnDisabled(_a->minusDisabled);
		auto minus = Ui::AnimButton("");
		auto minusData = Entity::Create();
		minusData.Add<SettingsBtnTag>(i, -1);
		minus->SetData(minusData);
		minus->ListenClickPressed(&SettingSys::OnVolumePress, this);
		minus->ListenClickReleased(&SettingSys::OnVolumeRelease, this);
		if (_d->volumes[i] <= 0.f)
			minus->Disable();
		_d->minusBtn[i] = minus;

		int percent = (int)std::round(_d->volumes[i] * 100.f);
		Ui::Begin({ 35, 0 }, false);
		_d->percentText[i] = Ui::Text(std::to_string(percent) + "%");
		Ui::End();

		Ui::SetAnimBtnIdle(_a->plusIdle);
		Ui::SetAnimBtnHover(_a->plusHover);
		Ui::SetAnimBtnPressed(_a->plusPressed);
		Ui::SetAnimBtnDisabled(_a->plusDisabled);
		auto plus = Ui::AnimButton("");
		auto plusData = Entity::Create();
		plusData.Add<SettingsBtnTag>(i, +1);
		plus->SetData(plusData);
		plus->ListenClickPressed(&SettingSys::OnVolumePress, this);
		plus->ListenClickReleased(&SettingSys::OnVolumeRelease, this);
		if (_d->volumes[i] >= 1.f)
			plus->Disable();
		_d->plusBtn[i] = plus;

		Ui::End();
	}
	Ui::End();

	Ui::SetCanvasLayoutDir(LayoutDir::LeftRight);
	Ui::SetCanvasLayoutAlignV(LayoutAlign::Middle);
	Ui::SetSpacing(4);
	Ui::Begin({ 200, 0 }, false);
	Ui::TextLoc("settings_fullscreen");
	auto fsCheck = Ui::Checkbox(&_d->fullscreen);
	fsCheck->checkSignal.Listen(&SettingSys::OnFullscreenToggle, this);
	Ui::End();

	Ui::SetCanvasLayoutDir(LayoutDir::LeftRight);
	Ui::SetCanvasLayoutAlignV(LayoutAlign::Middle);
	Ui::SetSpacing(0);
	Ui::Begin({ 200, 0 }, false);
	Ui::TextLoc("settings_fps_max");
	Ui::SetAnimBtnIdle(_a->minusIdle);
	Ui::SetAnimBtnHover(_a->minusHover);
	Ui::SetAnimBtnPressed(_a->minusPressed);
	Ui::SetAnimBtnDisabled(_a->minusDisabled);
	_d->fpsMinusBtn = Ui::AnimButton("");
	_d->fpsMinusBtn->ListenClickPressed(&SettingSys::OnFpsMinus, this);
	Ui::Begin({ 50, 0 }, false);
	_d->fpsText = Ui::Text(FpsLabel());
	Ui::End();
	Ui::SetAnimBtnIdle(_a->plusIdle);
	Ui::SetAnimBtnHover(_a->plusHover);
	Ui::SetAnimBtnPressed(_a->plusPressed);
	Ui::SetAnimBtnDisabled(_a->plusDisabled);
	_d->fpsPlusBtn = Ui::AnimButton("");
	_d->fpsPlusBtn->ListenClickPressed(&SettingSys::OnFpsPlus, this);
	Ui::End();
	RefreshFpsRow();

	Ui::BtnContext("red");
	Ui::SetButtonPadding({ 4, 2 });
	auto close = Ui::ButtonLoc("settings_quit");
	close->ListenClickReleased(&SettingSys::OnCloseClick, this);

	Ui::End();
}

void SettingSys::DestroySettingsUI()
{
	Ui::Destroy(_d->settingsCanvas);
	for (int i = 0; i < SettingData::Count; i++)
	{
		_d->channelIcons[i] = nullptr;
		_d->percentText[i] = nullptr;
		_d->plusBtn[i] = nullptr;
		_d->minusBtn[i] = nullptr;
	}
	_d->heldBtn = nullptr;
	_d->fpsText = nullptr;
	_d->fpsMinusBtn = nullptr;
	_d->fpsPlusBtn = nullptr;
}

void SettingSys::RefreshRow(int channel)
{
	if (_d->percentText[channel])
	{
		int percent = (int)std::round(_d->volumes[channel] * 100.f);
		Ui::UpdateText(_d->percentText[channel], std::to_string(percent) + "%");
	}
	if (_d->minusBtn[channel])
	{
		if (_d->volumes[channel] <= 0.f)
			_d->minusBtn[channel]->Disable();
		else
			_d->minusBtn[channel]->Enable();
	}
	if (_d->plusBtn[channel])
	{
		if (_d->volumes[channel] >= 1.f)
			_d->plusBtn[channel]->Disable();
		else
			_d->plusBtn[channel]->Enable();
	}
}

void SettingSys::RefreshIcon(int channel)
{
	if (_d->channelIcons[channel])
		_d->channelIcons[channel]->SetSprite(IconSpriteFor(channel));
}

void SettingSys::RefreshFpsRow()
{
	if (_d->fpsText)
		Ui::UpdateText(_d->fpsText, FpsLabel());
	int idx = FpsPresetIndex(_d->fpsCap);
	if (_d->fpsMinusBtn)
	{
		if (idx <= 0) _d->fpsMinusBtn->Disable();
		else _d->fpsMinusBtn->Enable();
	}
	if (_d->fpsPlusBtn)
	{
		if (idx >= kFpsPresetCount - 1) _d->fpsPlusBtn->Disable();
		else _d->fpsPlusBtn->Enable();
	}
}

String SettingSys::FpsLabel() const
{
	if (_d->fpsCap != 0)
		return std::to_string(_d->fpsCap);
	auto loc = Assets::Get<Textual>("settings_fps_unlimited");
	return loc ? *loc : String("settings_fps_unlimited");
}
