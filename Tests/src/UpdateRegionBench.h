#pragma once

#include <SandCastle.h>
#include <vector>
#include <cstring>
using namespace SandCastle;

//Texture::UpdateRegion on a big texture (#47): many small regions, with and without a source row stride.
//Run it: in main.cpp, #include "UpdateRegionBench.h" and call UpdateRegionBench().
//
//A 1024x1024 page (Nearest, no mipmaps: girlfriend's burn atlas pages) shown on screen, and a 1024x1024 CPU
//copy of it. Each frame, N square regions of the CPU copy change colour and are uploaded.
//
//M:          the mode, in turn:
//            - Stride: one UpdateRegion per region, straight from the CPU copy (srcRowPixels = 1024).
//            - Packed: one UpdateRegion per region, each first copied into a packed buffer (the old way).
//            - Page:   one UpdateRegion of the whole page.
//Up / Down:  more / fewer regions a frame (16, 64, 256, 1024), each 16x16.
//
//Every second the log prints, for the mode: the UpdateRegion calls' CPU time per frame (ms), the bytes uploaded per
//frame, the time per MB, and the frame time.
//
//Right:
//- Stride and Packed show the same picture: squares flickering to new colours all over the page, never
//  smeared or sheared (a wrong stride shears them diagonally).
//- Stride and Packed cost about what their bytes do: 256 regions of 16x16 (256 KB) cost far less than one
//  Page upload (4 MB), and time per MB stays roughly flat as N grows. Before #47 each small call orphaned and
//  mapped a 4 MB buffer, so 256 small calls cost far more than one Page upload.
//- No error in the log.
class UpdateRegionBenchSys : public System
{
public:
	static constexpr int kSide = 1024;
	static constexpr int kRect = 16;

	void Start() override
	{
		TextureImportSettings settings;
		settings.filtering = TextureFiltering::Nearest;
		settings.wrapping = TextureWrapping::Clamp;
		settings.pixelPerUnit = 1.f;
		settings.useMipmaps = false;
		settings.keepData = false;
		m_texture = new Texture(kSide, kSide, settings);
		m_pixels.assign((size_t)kSide * kSide, 0xff202020u);
		m_texture->UpdateRegion(0, 0, kSide, kSide, m_pixels.data());

		Sprite* sprite = new Sprite(m_texture);
		Entity e = Entity::CreateSprite();
		e.Get<SpriteRender>()->SetSprite(sprite);
		Camera::main->zoom = 1.f / 1100.f;

		auto map = Inputs::CreateInputMap("updateregion");
		map->CreateButtonInput("Mode")->BindKey(Key::Scancode::M);
		map->CreateButtonInput("More")->BindKey(Key::Scancode::Up);
		map->CreateButtonInput("Fewer")->BindKey(Key::Scancode::Down);
		map->GetInput("Mode")->signal.Listen(&UpdateRegionBenchSys::OnMode, this);
		map->GetInput("More")->signal.Listen(&UpdateRegionBenchSys::OnMore, this);
		map->GetInput("Fewer")->signal.Listen(&UpdateRegionBenchSys::OnFewer, this);
		LOG_INFO("UpdateRegionBench: mode " + String(s_modes[m_mode]) + ", " + std::to_string(m_count) + " regions");
	}

	void Update() override
	{
		const int count = m_count;
		const int cells = kSide / kRect;
		double callSeconds = 0.0;
		int64_t bytes = 0;
		for (int i = 0; i < count; i++)
		{
			const int cx = (int)Random::Range(0, cells - 1);
			const int cy = (int)Random::Range(0, cells - 1);
			const uint32_t color = 0xff000000u | ((uint32_t)Random::Range(0, 0xffffff));
			const int x0 = cx * kRect;
			const int y0 = cy * kRect;
			for (int y = 0; y < kRect; y++)
			{
				uint32_t* row = m_pixels.data() + (size_t)(y0 + y) * kSide + x0;
				for (int x = 0; x < kRect; x++)
					row[x] = (x == 0 || y == 0) ? 0xff000000u : color; //a dark edge shows any shear
			}
			if (m_mode == 0)
			{
				Clock c;
				m_texture->UpdateRegion(x0, y0, kRect, kRect, m_pixels.data() + (size_t)y0 * kSide + x0, kSide);
				callSeconds += (float)c.GetElapsed();
				bytes += (int64_t)kRect * kRect * 4;
			}
			else if (m_mode == 1)
			{
				Clock c;
				m_packed.resize((size_t)kRect * kRect);
				for (int y = 0; y < kRect; y++)
					std::memcpy(m_packed.data() + (size_t)y * kRect, m_pixels.data() + (size_t)(y0 + y) * kSide + x0,
						(size_t)kRect * sizeof(uint32_t));
				m_texture->UpdateRegion(x0, y0, kRect, kRect, m_packed.data());
				callSeconds += (float)c.GetElapsed();
				bytes += (int64_t)kRect * kRect * 4;
			}
		}
		if (m_mode == 2)
		{
			Clock c;
			m_texture->UpdateRegion(0, 0, kSide, kSide, m_pixels.data());
			callSeconds += (float)c.GetElapsed();
			bytes += (int64_t)kSide * kSide * 4;
		}

		m_sumCallMs += callSeconds * 1000.0;
		m_sumBytes += bytes;
		m_sumFrameMs += (float)Time::UnscaledDelta() * 1000.0;
		m_frames++;
		m_window += (float)Time::UnscaledDelta();
		if (m_window >= 1.f)
		{
			const double callMs = m_sumCallMs / m_frames;
			const double kb = (double)m_sumBytes / m_frames / 1024.0;
			const double msPerMb = kb > 0.0 ? callMs / (kb / 1024.0) : 0.0;
			LOG_INFO("UpdateRegionBench " + String(s_modes[m_mode]) + " x" + std::to_string(m_mode == 2 ? 1 : count)
				+ ": calls " + std::to_string(callMs) + " ms/frame, " + std::to_string(kb) + " KB/frame, "
				+ std::to_string(msPerMb) + " ms/MB, frame " + std::to_string(m_sumFrameMs / m_frames) + " ms");
			m_sumCallMs = 0.0;
			m_sumBytes = 0;
			m_sumFrameMs = 0.0;
			m_frames = 0;
			m_window = 0.f;
		}
	}

	void OnMode(InputSignal* signal)
	{
		m_mode = (m_mode + 1) % 3;
		LOG_INFO("UpdateRegionBench: mode " + String(s_modes[m_mode]));
	}
	void OnMore(InputSignal* signal)
	{
		m_count = std::min(1024, m_count * 4);
		LOG_INFO("UpdateRegionBench: " + std::to_string(m_count) + " regions");
	}
	void OnFewer(InputSignal* signal)
	{
		m_count = std::max(16, m_count / 4);
		LOG_INFO("UpdateRegionBench: " + std::to_string(m_count) + " regions");
	}

private:
	static inline const char* s_modes[3] = { "Stride", "Packed", "Page" };
	Texture* m_texture = nullptr;
	std::vector<uint32_t> m_pixels;
	std::vector<uint32_t> m_packed;
	int m_mode = 0;
	int m_count = 256;
	double m_sumCallMs = 0.0;
	int64_t m_sumBytes = 0;
	double m_sumFrameMs = 0.0;
	int m_frames = 0;
	float m_window = 0.f;
};

void UpdateRegionBench()
{
	Engine::Init();
	Window::SetClearColor(Vec4f(0.25f, 0.25f, 0.3f, 1.f));
	Systems::Push<UpdateRegionBenchSys>();
	Engine::Launch();
}
