#pragma once

#include <SandCastle.h>
using namespace SandCastle;

//Show/hide a sprite entity (#62): SpriteRender::SetVisible / IsVisible.
//Run it: in main.cpp, #include "SpriteVisibleTest.h" and call SpriteVisibleTest().
//
//Two trollfaces. The left one hides and shows itself every second; the right one stays.
//H: hide / show the right one by hand.
//
//Right: the left sprite blinks without being destroyed (same entity, same position);
//the right one hides and shows on H. Stats (ImGui): a hidden sprite adds no quad.
class SpriteVisibleTestSys : public System
{
public:
	void Start() override
	{
		m_blink = Entity::CreateSprite("trollface.png_0_0");
		m_blink.gtr()->SetPosition(-150.f, 0.f, 0.f);
		m_still = Entity::CreateSprite("trollface.png_0_0");
		m_still.gtr()->SetPosition(150.f, 0.f, 0.f);

		auto map = Inputs::CreateInputMap("visible");
		map->CreateButtonInput("Hide")->BindKey(Key::Scancode::H);
		map->GetInput("Hide")->signal.Listen(&SpriteVisibleTestSys::OnHide, this);
	}

	void Update() override
	{
		m_time += (float)Time::Delta();
		if (m_time >= 1.f)
		{
			m_time = 0.f;
			auto render = m_blink.Get<SpriteRender>();
			render->SetVisible(!render->IsVisible());
		}
	}

	void OnHide(InputSignal* signal)
	{
		auto render = m_still.Get<SpriteRender>();
		render->SetVisible(!render->IsVisible());
	}

	Entity m_blink;
	Entity m_still;
	float m_time = 0.f;
};

void SpriteVisibleTest()
{
	Engine::Init();
	Systems::Push<SpriteVisibleTestSys>();
	Engine::Launch();
}
