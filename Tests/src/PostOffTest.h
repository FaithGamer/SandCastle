#pragma once

#include <SandCastle.h>
#include <imgui/imgui.h>
using namespace SandCastle;

//A scene post pass that costs nothing while it's off (#63).
//Run it: in main.cpp, #include "PostOffTest.h" and call PostOffTest().
//
//Rows of unzoom_char.png on a layer ("scene"), and a bar of them on a post-excluded
//layer ("hud") at the bottom. Two post passes, added once before Engine::Launch, both
//at uIntensity 0 (off):
//- Scene stage: post_grey (greyscale), the scene only, never the HUD.
//- Frame stage: post_tint (red tint), the whole frame, the HUD included.
//
//G: grey pass on / off (uIntensity 1 / 0).
//T: tint pass on / off.
//
//Right (the "GPU sections" ImGui window lists the GPU profiler's sections; they
//update every half second):
//- Both off (the start): colours as they are, and NO `post ...` section: the frame
//  goes straight to the window, as with no chain. The window says "post target: unused".
//- G on: the scene is grey, the HUD row stays in colour; one `post post_grey.shader`.
//- T on (G off): everything reddish, HUD too; one `post post_tint.shader`, no grey one.
//- Both on: grey scene, then everything tinted; both sections.
//- Back to both off: the post sections go (within a second) and nothing else changes on
//  screen. The HUD row stays on top of the scene in every case.
class PostOffTestSys : public System
{
public:
	PostOffTestSys()
	{
		//Before Engine::Launch, like a game's start-up chain.
		m_grey = Renderer2D::CreateMaterial(Assets::Get<Shader>("post_grey.shader"), true);
		m_tint = Renderer2D::CreateMaterial(Assets::Get<Shader>("post_tint.shader"), true);
		m_grey->SetFloat("uIntensity", 0.f);
		m_tint->SetFloat("uIntensity", 0.f);
		Renderer2D::AddPostProcessMaterial(m_grey, Renderer2D::PostStage::Scene);
		Renderer2D::AddPostProcessMaterial(m_tint, Renderer2D::PostStage::Frame);
	}

	void Start() override
	{
		LayerID scene = Renderer2D::AddLayer("scene");
		LayerID hud = Renderer2D::AddLayer("hud");
		Renderer2D::SetLayerExcludeFromPost(hud, true);

		for (int y = 0; y < 3; y++)
			for (int x = 0; x < 9; x++)
			{
				Entity e = Entity::CreateSprite("unzoom_char.png_0_0");
				e.gtr()->SetPosition(-240.f + 60.f * (float)x, -60.f + 90.f * (float)y, 0);
				e.Get<SpriteRender>()->SetLayer(scene);
			}
		for (int x = 0; x < 5; x++)
		{
			Entity e = Entity::CreateSprite("unzoom_char.png_0_0");
			e.gtr()->SetPosition(-120.f + 60.f * (float)x, -140.f, 0);
			e.Get<SpriteRender>()->SetLayer(hud);
		}

		auto map = Inputs::CreateInputMap("postoff");
		map->CreateButtonInput("Grey")->BindKey(Key::Scancode::G);
		map->CreateButtonInput("Tint")->BindKey(Key::Scancode::T);
		map->GetInput("Grey")->signal.Listen(&PostOffTestSys::OnGrey, this);
		map->GetInput("Tint")->signal.Listen(&PostOffTestSys::OnTint, this);

		Window::SetSize(1280, 720);
		Log();
	}

	int GetUsedMethod() override { return ImGui; }

	void OnImGui() override
	{
		const GpuProfiler::Profile& profile = Renderer2D::GetGpuProfile();
		ImGui::Begin("GPU sections");
		ImGui::Text("grey %s, tint %s (G / T)", m_greyOn ? "on" : "off", m_tintOn ? "on" : "off");
		if (!profile.supported)
			ImGui::Text("No GPU timestamps on this driver.");
		bool post = false;
		for (const auto& section : profile.sections)
		{
			ImGui::Text("%s%-28s %.3f ms", section.within ? "  " : "", section.label.c_str(), section.ms);
			if (section.label.rfind("post ", 0) == 0)
				post = true;
		}
		ImGui::Separator();
		ImGui::Text("post target: %s", post ? "in use" : "unused");
		ImGui::Text("frame %.3f ms / interval %.3f ms", profile.frameMs, profile.intervalMs);
		ImGui::End();
	}

private:
	void OnGrey(InputSignal* signal)
	{
		m_greyOn = !m_greyOn;
		m_grey->SetFloat("uIntensity", m_greyOn ? 1.f : 0.f);
		Log();
	}
	void OnTint(InputSignal* signal)
	{
		m_tintOn = !m_tintOn;
		m_tint->SetFloat("uIntensity", m_tintOn ? 1.f : 0.f);
		Log();
	}
	void Log()
	{
		LOG_INFO("Post off test: grey {0}, tint {1}. G: grey, T: tint.",
			m_greyOn ? "on" : "off", m_tintOn ? "on" : "off");
	}

	Material* m_grey = nullptr;
	Material* m_tint = nullptr;
	bool m_greyOn = false;
	bool m_tintOn = false;
};

void PostOffTest()
{
	Engine::Init();
	Window::SetClearColor(Vec4f(0.25f, 0.25f, 0.3f, 1.f));
	Systems::Push<PostOffTestSys>();
	Engine::Launch();
}
