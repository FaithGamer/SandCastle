#pragma once

#include <SandCastle.h>
using namespace SandCastle;

//Letterbox crop on layers whose pixels aren't the window's (#37), and AddArtLayer.
//Run it: in main.cpp, #include "LayerCropTest.h" and call LayerCropTest().
//
//A 16:9 pixel-art camera (pxStep 360, crop on) in a 1280x800 window (Steam Deck):
//the render area is 1280x720, with 40-pixel black bars above and below. 360.png is
//the whole 640x360 art area (green, a marker in each corner), drawn with crop.frag,
//a quad shader with the scaffold's letterbox crop (Tests' own default.frag has none).
//
//Space: move the picture to the next layer: full (window-sized), fixed (200 rows),
//       art (AddArtLayer: 400 rows at 1280x800, 360 at 1920x1080, 384 at 1366x768).
//S:     next window size.
//
//Right on every layer: the green fills the render area exactly, from bar to bar.
//On the art layer the 4 corner markers are all there, sharp (one layer pixel per
//art pixel); on the fixed one they can blur or drop (200 rows for 360 art rows).
//The bug was: on the fixed and art layers rows went missing inside the area (the
//crop compared layer pixels with a pad in window pixels).
class LayerCropTestSys : public System
{
public:
	void Start() override
	{
		m_layers[0] = Renderer2D::AddLayer("crop_full");
		m_layers[1] = Renderer2D::AddLayer("crop_fixed", 200);
		m_layers[2] = Renderer2D::AddArtLayer("crop_art");

		Material* crop = Renderer2D::CreateMaterial(Assets::Get<Shader>("crop.shader"));
		m_picture = Entity::CreateSprite("360.png_0_0");
		m_picture.gtr()->SetPosition(0, 0, 0);
		m_picture.Get<SpriteRender>()->SetMaterial(crop->GetID());

		auto map = Inputs::CreateInputMap("crop");
		map->CreateButtonInput("Layer")->BindKey(Key::Scancode::Space);
		map->CreateButtonInput("Size")->BindKey(Key::Scancode::S);
		map->GetInput("Layer")->signal.Listen(&LayerCropTestSys::OnLayer, this);
		map->GetInput("Size")->signal.Listen(&LayerCropTestSys::OnSize, this);

		Window::SetSize(s_sizes[0].x, s_sizes[0].y);
		Show();
	}

private:
	void OnLayer(InputSignal* signal)
	{
		m_layer = (m_layer + 1) % 3;
		Show();
	}
	void OnSize(InputSignal* signal)
	{
		m_size = (m_size + 1) % 4;
		Window::SetSize(s_sizes[m_size].x, s_sizes[m_size].y);
		Show();
	}
	void Show()
	{
		static const char* names[3] = { "full (window-sized)", "fixed (200 rows)", "art (AddArtLayer)" };
		m_picture.Get<SpriteRender>()->SetLayer(m_layers[m_layer]);
		LOG_INFO("Crop test: picture on the {0} layer, window {1}x{2}. Space: next layer, S: next size.",
			names[m_layer], s_sizes[m_size].x, s_sizes[m_size].y);
	}

	static inline const Vec2u s_sizes[4] = { { 1280, 800 }, { 1920, 1080 }, { 1366, 768 }, { 1280, 720 } };
	LayerID m_layers[3] = { 0, 0, 0 };
	int m_layer = 0;
	int m_size = 0;
	Entity m_picture;
};

void LayerCropTest()
{
	Engine::Init();
	Window::SetClearColor(Vec4f(0, 0, 0, 1.f));
	Camera::Constraints constraints;
	constraints.SetDefault();
	Camera::main->SetConstraints(constraints);
	Systems::Push<LayerCropTestSys>();
	Engine::Launch();
}
