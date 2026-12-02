#include "npch.h"
#include "GoodSys.h"

// A comment that says Ui::Begin and Assets::Get<Sprite>("x") is not code.
static const char* kNote = "Ui::Text and Assets::Get<Sprite> inside a string";

void GoodSys::LinkCallbacks()
{
	PushEnter(GameState::Run, &GoodSys::OnEnterRun);
	PushUpdate(GameState::Run, &GoodSys::OnRunUpdate);
	PushFixedUpdate(GameState::Run, &GoodSys::OnRunFixedUpdate);
	PushLateUpdate(GameState::Run,
		&GoodSys::OnRunLateUpdate);
}

void GoodSys::LoadAssets()
{
	_a->icon = Assets::Get<Sprite>("icon.png_0_0");
	auto pick = [this](const char* name) { return Assets::Get<Animation>(name); };
	_a->idle = pick("idle.anim");
	LoadSprites();
}

void GoodSys::LoadSprites()
{
	if (_a->icon)
	{
		_a->frames.push_back(Assets::Get<Sprite>("icon.png_0_1"));
	}
}

void GoodSys::OnRunUpdate()
{
	// Localized text is looked up when shown: allowed anywhere.
	_d->label = Assets::Get<Textual>("good_label");
	_d->folder = Assets::GetFolder();
}
