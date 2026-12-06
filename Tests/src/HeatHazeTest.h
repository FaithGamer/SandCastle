#pragma once

#include <SandCastle.h>
using namespace SandCastle;

//A compositor reading the layers below it (#45): Renderer2D::BindLayerBelow.
//Run it: in main.cpp, #include "HeatHazeTest.h" and call HeatHazeTest().
//
//A 16:9 pixel-art camera (pxStep 360, crop on), 1920x1080. Background: rows of
//unzoom_char.png (striped, 1-pixel detail) on a window-sized layer, under them the
//window's clear colour. Above: an art layer ("haze") holding three soft blobs
//(haze_blob.png: white, alpha fading from the centre out) that drift up. Its compositor, heat_haze.frag, reads the frame
//composited so far at slot 2 and writes it bent where the blobs are: a heat haze.
//
//H:         haze on / off (off: BindLayerBelow(haze, 0) and the default layer material,
//           so the blobs show as they are: soft white blobs).
//Up / Down: pxZoom 1, 1/3, 0.215 (the haze is an art layer: zoomed out it's downsampled,
//           ArtUnzoom::Smooth).
//S:         haze strength 4, 10, 24 screen pixels.
//
//Right:
//- Haze on: inside each blob the characters behind wave and wobble (strongest at the
//  blob's centre, fading out at its edge); no grey disc, no black hole, no seam at the
//  blob's edge. The background outside the blobs is untouched.
//- Haze off: three soft white blobs, nothing bent.
//- Resize the window, toggle fullscreen, zoom out (Down): the bent image stays aligned
//  with what's around it (no shift, no stretch at the blob's edge).
//- GPU profiler (ImGui): a `below haze` section before `composite haze`, only while on.
class HeatHazeTestSys : public System
{
public:
	void Start() override
	{
		m_bg = Renderer2D::AddLayer("haze_bg");
		m_hazeMat = Renderer2D::CreateMaterial(Assets::Get<Shader>("heat_haze.shader"), true);
		m_plainMat = Renderer2D::CreateMaterial(Assets::Get<Shader>("default_layer.shader"), true);
		m_haze = Renderer2D::AddArtLayer("haze", m_hazeMat);

		for (int y = 0; y < 3; y++)
			for (int x = 0; x < 9; x++)
			{
				Entity e = Entity::CreateSprite("unzoom_char.png_0_0");
				e.gtr()->SetPosition(-240.f + 60.f * (float)x, -90.f + 90.f * (float)y, 0);
				e.Get<SpriteRender>()->SetLayer(m_bg);
			}
		for (int i = 0; i < 3; i++)
		{
			Entity blob = Entity::CreateSprite("haze_blob.png_0_0");
			blob.gtr()->SetScale(1.5f, 2.f);
			blob.Get<SpriteRender>()->SetLayer(m_haze);
			m_blobs[i] = blob;
		}

		auto map = Inputs::CreateInputMap("haze");
		map->CreateButtonInput("Haze")->BindKey(Key::Scancode::H);
		map->CreateButtonInput("In")->BindKey(Key::Scancode::Up);
		map->CreateButtonInput("Out")->BindKey(Key::Scancode::Down);
		map->CreateButtonInput("Strength")->BindKey(Key::Scancode::S);
		map->GetInput("Haze")->signal.Listen(&HeatHazeTestSys::OnHaze, this);
		map->GetInput("In")->signal.Listen(&HeatHazeTestSys::OnIn, this);
		map->GetInput("Out")->signal.Listen(&HeatHazeTestSys::OnOut, this);
		map->GetInput("Strength")->signal.Listen(&HeatHazeTestSys::OnStrength, this);

		Window::SetSize(1920, 1080);
		Camera::main->SetPxZoom(s_zooms[m_zoom]);
		m_hazeMat->SetFloat("uStrength", s_strengths[m_strength]);
		SetHaze(true);
	}

	void Update() override
	{
		m_time += (float)Time::Delta();
		m_hazeMat->SetFloat("uTime", m_time);
		for (int i = 0; i < 3; i++)
		{
			//Each blob rises from y -150 to 150 and starts over.
			float t = std::fmod(m_time * 0.05f + (float)i / 3.f, 1.f);
			float x = -150.f + 150.f * (float)i + 20.f * std::sin(m_time * 0.7f + (float)i);
			m_blobs[i].gtr()->SetPosition(x, -150.f + 300.f * t, 0);
		}
	}

private:
	void SetHaze(bool on)
	{
		m_on = on;
		Renderer2D::SetLayerMaterial(m_haze, on ? m_hazeMat : m_plainMat);
		Renderer2D::BindLayerBelow(m_haze, on ? 2 : 0);
		Log();
	}
	void OnHaze(InputSignal* signal) { SetHaze(!m_on); }
	void OnIn(InputSignal* signal) { Zoom(m_zoom - 1); }
	void OnOut(InputSignal* signal) { Zoom(m_zoom + 1); }
	void Zoom(int step)
	{
		m_zoom = std::clamp(step, 0, s_zoomCount - 1);
		if (std::abs(Camera::main->SnapPxZoom(s_zooms[m_zoom]) - s_zooms[m_zoom]) < 0.001f)
			Camera::main->SetPxZoom(s_zooms[m_zoom]);
		else
			Camera::main->SetPxZoomUnsnapped(s_zooms[m_zoom]);
		Log();
	}
	void OnStrength(InputSignal* signal)
	{
		m_strength = (m_strength + 1) % 3;
		m_hazeMat->SetFloat("uStrength", s_strengths[m_strength]);
		Log();
	}
	void Log()
	{
		LOG_INFO("Heat haze test: haze {0}, pxZoom {1}, strength {2}px. H: haze, Up/Down: zoom, S: strength.",
			m_on ? "on" : "off", Camera::main->GetPxZoom(), s_strengths[m_strength]);
	}

	static constexpr int s_zoomCount = 3;
	static inline const float s_zooms[s_zoomCount] = { 1.f, 1.f / 3.f, 0.215f };
	static inline const float s_strengths[3] = { 4.f, 10.f, 24.f };
	LayerID m_bg = 0;
	LayerID m_haze = 0;
	Material* m_hazeMat = nullptr;
	Material* m_plainMat = nullptr;
	Entity m_blobs[3];
	bool m_on = true;
	int m_zoom = 0;
	int m_strength = 1;
	float m_time = 0.f;
};

void HeatHazeTest()
{
	Engine::Init();
	Window::SetClearColor(Vec4f(0.25f, 0.25f, 0.3f, 1.f));
	Camera::Constraints constraints;
	constraints.SetDefault();
	Camera::main->SetConstraints(constraints);
	Systems::Push<HeatHazeTestSys>();
	Engine::Launch();
}
