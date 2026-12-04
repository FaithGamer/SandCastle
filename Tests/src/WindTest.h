#pragma once

#include <SandCastle/SandCastle.h>
#include <stb/stb_image.h>
#include <algorithm>
#include <cmath>

// Item #46: GPU particle pools ride a wind texture (Renderer2D::SetGpuParticleWind).
// Run it: in main.cpp, #include "WindTest.h" and call WindTest().
//
// Five pools, each a row of particles spawned at the same spot on the left, still
// (velocity 0), living 1 second. Top to bottom:
// - RED:    a constant rightward wind texture over the whole view -> a streak to the right.
// - GREEN:  a zero wind texture over the whole view -> a dot, exactly like BLUE.
// - BLUE:   no wind texture (as before #46) -> a dot.
// - WHITE:  rightward wind, but its rect is the right half of the view: the particles
//           are outside it, so they get no wind -> a dot.
// - YELLOW: a 1x2 texture, bottom row rightward, top row zero, its rect starting just
//           under the row: rows are bottom-first, so it streaks right like RED.
// After 1.5 s the test takes a screenshot (wind_test.png, next to the exe), measures
// each colour's mean X, logs PASS/FAIL, and closes by itself (see logfile.txt).

namespace WindTests
{
	static int passed = 0;
	static int failed = 0;

	inline void Check(bool condition, const char* name)
	{
		if (condition)
		{
			passed++;
			LOG_INFO("PASS: {0}", name);
		}
		else
		{
			failed++;
			LOG_ERROR("FAIL: {0}", name);
		}
	}

	enum Row { Red, Green, Blue, White, Yellow, RowCount };

	struct WindTestSys : public SandCastle::System
	{
		static constexpr const char* kShot = "wind_test.png";
		SandCastle::GpuParticleSystemId pools[RowCount] = {};
		SandCastle::Vec2f origin[RowCount];
		float size = 0.1f;
		int frame = 0;
		double elapsed = 0.;
		bool shotAsked = false;

		int GetUsedMethod() override { return Updt; }

		void Start() override
		{
			using namespace SandCastle;
			//The visible world, from the window's corners.
			Vec2i win = Window::GetSize();
			Vec2u winU = { (unsigned)win.x, (unsigned)win.y };
			Vec3f a = Camera::main->ScreenToWorld(Vec2f(0.f, 0.f), winU);
			Vec3f b = Camera::main->ScreenToWorld(Vec2f((float)win.x, (float)win.y), winU);
			float left = std::min(a.x, b.x), right = std::max(a.x, b.x);
			float bottom = std::min(a.y, b.y), top = std::max(a.y, b.y);
			float w = right - left, h = top - bottom;
			size = h * 0.04f;

			LayerID layer = Renderer2D::AddLayer("wind");
			GpuParticleSystemDesc desc;
			desc.capacity = 1024;
			desc.layer = layer;
			desc.sprite = Assets::Get<Sprite>("square.png_0_0");
			for (int r = 0; r < RowCount; r++)
			{
				pools[r] = Renderer2D::CreateGpuParticleSystem(desc);
				origin[r] = Vec2f(left + w * 0.2f, top - h * (0.15f + 0.175f * r));
			}

			//Wind speed: 40% of the view's width per second.
			const float speed = w * 0.4f;
			const Rect view(left, top, w, h);
			float rightward[2 * 4 * 3];
			float zero[2 * 4 * 3] = {};
			for (int i = 0; i < 4 * 3; i++)
			{
				rightward[2 * i] = speed;
				rightward[2 * i + 1] = 0.f;
			}
			Renderer2D::SetGpuParticleWind(pools[Red], view, rightward, 4, 3);
			Renderer2D::SetGpuParticleWind(pools[Green], view, zero, 4, 3);
			Renderer2D::SetGpuParticleWind(pools[White], Rect(left + w * 0.5f, top, w * 0.5f, h), rightward, 4, 3);
			//Bottom row rightward, top row zero; the particles' row is 1/8 up the rect,
			//under the bottom row's centre (1/4 up), so they get the bottom row's wind.
			float split[4] = { speed, 0.f, 0.f, 0.f };
			const float yb = origin[Yellow].y - h * 0.05f;
			Renderer2D::SetGpuParticleWind(pools[Yellow], Rect(left, yb + h * 0.4f, w, h * 0.4f), split, 1, 2);
		}

		void Update() override
		{
			using namespace SandCastle;
			frame++;
			elapsed += Time::Delta();
			static const Color colors[RowCount] = {
				Color(255, 0, 0, 255), Color(0, 255, 0, 255), Color(0, 0, 255, 255),
				Color(255, 255, 255, 255), Color(255, 255, 0, 255) };
			if (!shotAsked)
			{
				for (int r = 0; r < RowCount; r++)
				{
					GpuParticleSpawn p;
					p.pos = Vec3f(origin[r].x, origin[r].y, 0.f);
					p.life = 1.f;
					p.sizeStart = p.sizeEnd = size;
					p.colorStart = p.colorEnd = colors[r];
					Renderer2D::EmitGpuParticle(pools[r], p);
				}
				if (elapsed > 1.5)
				{
					Renderer2D::SaveScreenshot(kShot);
					shotAsked = true;
				}
				return;
			}
			if (Renderer2D::PendingScreenshots() > 0)
				return;
			Measure();
			LOG_INFO("--Wind test suite: {0} passed, {1} failed--", passed, failed);
			Engine::Stop();
		}

		void Measure()
		{
			int w = 0, h = 0, n = 0;
			unsigned char* px = stbi_load(kShot, &w, &h, &n, 3);
			Check(px != nullptr, "the screenshot was written and loads");
			if (!px)
				return;
			double sum[RowCount] = {};
			int count[RowCount] = {};
			for (int y = 0; y < h; y++)
			{
				for (int x = 0; x < w; x++)
				{
					const unsigned char* c = px + 3 * (y * w + x);
					bool r = c[0] > 160, g = c[1] > 160, b = c[2] > 160;
					int row = -1;
					if (r && g && b) row = White;
					else if (r && g) row = Yellow;
					else if (r) row = Red;
					else if (g) row = Green;
					else if (b) row = Blue;
					if (row < 0)
						continue;
					sum[row] += x;
					count[row]++;
				}
			}
			stbi_image_free(px);

			double mean[RowCount] = {};
			for (int r = 0; r < RowCount; r++)
				mean[r] = count[r] ? sum[r] / count[r] : -1.;
			LOG_INFO("Wind test mean X (px of {0}): red {1}, green {2}, blue {3}, white {4}, yellow {5}",
				w, mean[Red], mean[Green], mean[Blue], mean[White], mean[Yellow]);

			Check(count[Red] && count[Green] && count[Blue] && count[White] && count[Yellow], "every pool drew particles");
			//Streak from the spawn to 40% of the view right: mean about 20% of it (10% of the width).
			Check(mean[Red] - mean[Blue] > w * 0.05, "a constant rightward wind texture drifts particles right");
			Check(std::abs(mean[Green] - mean[Blue]) < 0.5, "a zero wind texture changes nothing");
			Check(std::abs(mean[White] - mean[Blue]) < 0.5, "particles outside the wind rect get no wind");
			Check(mean[Yellow] - mean[Blue] > w * 0.05, "wind rows are bottom row first");
			Check(count[Green] == count[Blue] && count[White] == count[Blue], "the still pools draw the same pixel count");
		}
	};
}

inline void WindTest()
{
	using namespace SandCastle;
	using namespace WindTests;

	Engine::Init();
	Window::SetClearColor(Vec4f(0, 0, 0, 1.f));
	LOG_INFO("--Wind test suite (#46)--");
	Systems::Push<WindTestSys>();
	Engine::Launch();
}
