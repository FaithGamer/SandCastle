#pragma once

#include <SandCastle.h>
using namespace SandCastle;

//A per-material blend mode for sprites (#59): RenderOptions::SetBlend(BlendMode::Additive).
//Run it: in main.cpp, #include "AdditiveBlendTest.h" and call AdditiveBlendTest().
//
//A 16:9 pixel-art camera (pxStep 360), 1920x1080. On a window-sized layer ("glow_bg"):
//rows of unzoom_char.png at the back (z 0.9), and four opaque squares (dark red, dark
//blue, grey, black, z 0) drawn with a second Alpha material created AFTER the glow
//material (so by material id the glow would be drawn first; the renderer draws a
//layer's Additive batches after its Alpha ones). Three orange glow halos
//(haze_blob.png: white, alpha fading from the centre out, tinted orange) drift left and
//right across them, with the glow material.
//
//B: glow blend Additive / Alpha.
//L: halos on their own layer ("glow", above glow_bg) / on glow_bg itself.
//Z: halos in front of the squares (z -0.5) / behind them (z 0.5, in front of the characters).
//
//Right:
//- Additive: each halo brightens what's behind it, the clear colour, characters and
//  squares alike: the black square shows an orange glow, the red one goes orange-yellow,
//  overlapping halos get brighter (toward yellow-white). Nothing behind a halo is darkened
//  or hidden; the characters stay readable through it. Same look on both layers (L).
//- Alpha: the halos are flat orange discs that cover and tint what's behind them.
//- Z behind, same layer (L on glow_bg), Additive: the squares hide the halo where they
//  are (depth test); it still lights the characters around them. On its own layer the
//  halo is composited over the whole glow_bg layer, so Z changes nothing there.
//- Stats (ImGui): draw calls don't change between Additive and Alpha.
class AdditiveBlendTestSys : public System
{
public:
	void Start() override
	{
		m_bg = Renderer2D::AddLayer("glow_bg");
		m_glow = Renderer2D::AddLayer("glow");
		//Created first, so its material id is lower than m_plainMat's.
		m_glowMat = Renderer2D::CreateMaterial(Assets::Get<Shader>("default.shader"));
		m_plainMat = Renderer2D::CreateMaterial(Assets::Get<Shader>("default.shader"));

		for (int y = 0; y < 5; y++)
			for (int x = 0; x < 11; x++)
			{
				Entity e = Entity::CreateSprite("unzoom_char.png_0_0");
				e.gtr()->SetPosition(-300.f + 60.f * (float)x, -140.f + 70.f * (float)y, 0.9f);
				e.Get<SpriteRender>()->SetLayer(m_bg);
			}
		const Color colors[4] = { Color(140, 20, 20, 255), Color(20, 30, 140, 255),
			Color(128, 128, 128, 255), Color(0, 0, 0, 255) };
		for (int i = 0; i < 4; i++)
		{
			Entity sq = Entity::CreateSprite("square.png_0_0");
			sq.gtr()->SetPosition(-225.f + 120.f * (float)i, -30.f, 0.f);
			sq.gtr()->SetScale(70.f, 70.f);
			auto sr = sq.Get<SpriteRender>();
			sr->SetLayer(m_bg);
			sr->SetMaterial(m_plainMat->GetID());
			sr->color = colors[i];
		}
		for (int i = 0; i < 3; i++)
		{
			Entity halo = Entity::CreateSprite("haze_blob.png_0_0");
			halo.gtr()->SetScale(2.5f, 2.5f);
			auto sr = halo.Get<SpriteRender>();
			sr->SetMaterial(m_glowMat->GetID());
			sr->color = Color(255, 140, 40, 255);
			m_halos[i] = halo;
		}

		auto map = Inputs::CreateInputMap("glow");
		map->CreateButtonInput("Blend")->BindKey(Key::Scancode::B);
		map->CreateButtonInput("Layer")->BindKey(Key::Scancode::L);
		map->CreateButtonInput("Z")->BindKey(Key::Scancode::Z);
		map->GetInput("Blend")->signal.Listen(&AdditiveBlendTestSys::OnBlend, this);
		map->GetInput("Layer")->signal.Listen(&AdditiveBlendTestSys::OnLayer, this);
		map->GetInput("Z")->signal.Listen(&AdditiveBlendTestSys::OnZ, this);

		Window::SetSize(1920, 1080);
		m_glowMat->GetRenderOptions()->SetBlend(BlendMode::Additive);
		ApplyLayer();
		Log();
	}

	void Update() override
	{
		m_time += (float)Time::Delta();
		float z = m_front ? -0.5f : 0.5f;
		for (int i = 0; i < 3; i++)
		{
			float x = -200.f + 170.f * (float)i + 90.f * std::sin(m_time * 0.4f + 2.f * (float)i);
			m_halos[i].gtr()->SetPosition(x, -30.f + 40.f * std::sin(m_time * 0.3f + (float)i), z);
		}
	}

private:
	void ApplyLayer()
	{
		for (int i = 0; i < 3; i++)
			m_halos[i].Get<SpriteRender>()->SetLayer(m_ownLayer ? m_glow : m_bg);
	}
	void OnBlend(InputSignal* signal)
	{
		m_additive = !m_additive;
		m_glowMat->GetRenderOptions()->SetBlend(m_additive ? BlendMode::Additive : BlendMode::Alpha);
		Log();
	}
	void OnLayer(InputSignal* signal)
	{
		m_ownLayer = !m_ownLayer;
		ApplyLayer();
		Log();
	}
	void OnZ(InputSignal* signal)
	{
		m_front = !m_front;
		Log();
	}
	void Log()
	{
		LOG_INFO("Additive blend test: {0}, on {1}, halos {2} the squares. B: blend, L: layer, Z: in front / behind.",
			m_additive ? "Additive" : "Alpha", m_ownLayer ? "their own layer" : "glow_bg",
			m_front ? "in front of" : "behind");
	}

	LayerID m_bg = 0;
	LayerID m_glow = 0;
	Material* m_glowMat = nullptr;
	Material* m_plainMat = nullptr;
	Entity m_halos[3];
	bool m_additive = true;
	bool m_ownLayer = true;
	bool m_front = true;
	float m_time = 0.f;
};

void AdditiveBlendTest()
{
	Engine::Init();
	Window::SetClearColor(Vec4f(0.25f, 0.25f, 0.3f, 1.f));
	Camera::Constraints constraints;
	constraints.SetDefault();
	Camera::main->SetConstraints(constraints);
	Systems::Push<AdditiveBlendTestSys>();
	Engine::Launch();
}
