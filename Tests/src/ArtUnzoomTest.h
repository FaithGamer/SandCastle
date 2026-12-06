#pragma once

#include <SandCastle.h>
using namespace SandCastle;

//Art layers zoomed out (#43): ArtUnzoom, Camera::SnapPxZoom / SetPxZoomUnsnapped.
//Run it: in main.cpp, #include "ArtUnzoomTest.h" and call ArtUnzoomTest().
//
//A 16:9 pixel-art camera (pxStep 360, crop on), 1920x1080. unzoom_char.png is a 48x64
//"character" made of 1-pixel detail: a 1-pixel black outline, a checkered head, a
//striped body and striped legs. Top row: on an art layer (AddArtLayer). Bottom row: on
//a window-sized layer (AddLayer), for comparison.
//
//Up / Down: next / previous zoom step (pxZoom 2, 1, 2/3, 1/3, 0.215), eased over
//           0.4 s with SetPxZoomUnsnapped, then set crisp with SetPxZoom (0.215 can't
//           be snapped at 1080p, so it stays unsnapped).
//M:         the art layer's ArtUnzoom: Smooth (default), Sharp, Fixed.
//P:         pan the camera slowly left and right (fractional speed), or stop.
//
//Right:
//- pxZoom 2/3: the top row keeps every stripe and checker square, crisp; the bottom
//  row too (2 screen pixels per world unit). Before #43 the top row lost pixels.
//- pxZoom 0.215, Smooth: the top row has no missing outline or stripe: the stripes
//  blend to pink, the checker to an even tint, the outline is a soft dark line all
//  round. Panning (P), the outline doesn't flicker. The bottom row (window layer, not
//  an art layer) drops rows and columns and shimmers as it pans.
//- Sharp at 0.215: crisp but with some rows missing on screen. Fixed: the old look,
//  missing rows and flickering outline.
//- While easing, the top row never loses its outline.
class ArtUnzoomTestSys : public System
{
public:
	void Start() override
	{
		m_art = Renderer2D::AddArtLayer("unzoom_art");
		m_window = Renderer2D::AddLayer("unzoom_window");

		for (int i = 0; i < 5; i++)
		{
			float x = -160.f + 80.f * (float)i;
			Entity top = Entity::CreateSprite("unzoom_char.png_0_0");
			top.gtr()->SetPosition(x, 40.f, 0);
			top.Get<SpriteRender>()->SetLayer(m_art);
			Entity bottom = Entity::CreateSprite("unzoom_char.png_0_0");
			bottom.gtr()->SetPosition(x, -40.f, 0);
			bottom.Get<SpriteRender>()->SetLayer(m_window);
		}

		auto map = Inputs::CreateInputMap("unzoom");
		map->CreateButtonInput("In")->BindKey(Key::Scancode::Up);
		map->CreateButtonInput("Out")->BindKey(Key::Scancode::Down);
		map->CreateButtonInput("Mode")->BindKey(Key::Scancode::M);
		map->CreateButtonInput("Pan")->BindKey(Key::Scancode::P);
		map->GetInput("In")->signal.Listen(&ArtUnzoomTestSys::OnIn, this);
		map->GetInput("Out")->signal.Listen(&ArtUnzoomTestSys::OnOut, this);
		map->GetInput("Mode")->signal.Listen(&ArtUnzoomTestSys::OnMode, this);
		map->GetInput("Pan")->signal.Listen(&ArtUnzoomTestSys::OnPan, this);

		Window::SetSize(1920, 1080);
		Camera::main->SetPxZoom(s_steps[m_step]);
		Log();
	}

	void Update() override
	{
		float dt = (float)Time::Delta();
		Camera* cam = Camera::main;
		if (m_easeT < 1.f)
		{
			m_easeT = std::min(1.f, m_easeT + dt / 0.4f);
			float t = m_easeT * m_easeT * (3.f - 2.f * m_easeT);
			float z = m_easeFrom + (m_easeTo - m_easeFrom) * t;
			if (m_easeT < 1.f)
				cam->SetPxZoomUnsnapped(z);
			else if (std::abs(cam->SnapPxZoom(m_easeTo) - m_easeTo) < 0.001f)
				cam->SetPxZoom(m_easeTo);
			else
				cam->SetPxZoomUnsnapped(m_easeTo); //can't be snapped: stays as it is
			if (m_easeT >= 1.f)
				Log();
		}
		if (m_pan)
		{
			m_panT += dt;
			Vec3f pos = cam->GetPosition();
			//7.3 world units a second at most: never a whole number of pixels a frame.
			pos.x = 60.f * std::sin(m_panT * 0.1217f);
			cam->SetPosition(pos);
		}
	}

private:
	void Ease(int step)
	{
		step = std::clamp(step, 0, s_count - 1);
		if (step == m_step)
			return;
		m_step = step;
		m_easeFrom = Camera::main->GetPxZoom();
		m_easeTo = s_steps[m_step];
		m_easeT = 0.f;
	}
	void OnIn(InputSignal* signal) { Ease(m_step - 1); }
	void OnOut(InputSignal* signal) { Ease(m_step + 1); }
	void OnMode(InputSignal* signal)
	{
		m_mode = (m_mode + 1) % 3;
		Renderer2D::SetArtLayerUnzoom(m_art, (ArtUnzoom)m_mode);
		Log();
	}
	void OnPan(InputSignal* signal)
	{
		m_pan = !m_pan;
		Log();
	}
	void Log()
	{
		static const char* modes[3] = { "Smooth", "Sharp", "Fixed" };
		LOG_INFO("Art unzoom test: pxZoom {0} (step {1}), art layer {2}, pan {3}. Up/Down: zoom, M: mode, P: pan.",
			Camera::main->GetPxZoom(), s_steps[m_step], modes[m_mode], m_pan ? "on" : "off");
	}

	static constexpr int s_count = 5;
	static inline const float s_steps[s_count] = { 2.f, 1.f, 2.f / 3.f, 1.f / 3.f, 0.215f };
	LayerID m_art = 0;
	LayerID m_window = 0;
	int m_step = 1;
	int m_mode = 0;
	bool m_pan = false;
	float m_panT = 0.f;
	float m_easeFrom = 1.f;
	float m_easeTo = 1.f;
	float m_easeT = 1.f;
};

void ArtUnzoomTest()
{
	Engine::Init();
	Window::SetClearColor(Vec4f(0.25f, 0.25f, 0.3f, 1.f));
	Camera::Constraints constraints;
	constraints.SetDefault();
	Camera::main->SetConstraints(constraints);
	Systems::Push<ArtUnzoomTestSys>();
	Engine::Launch();
}
