#pragma once

#include <SandCastle/SandCastle.h>
#include <imgui/imgui.h>
#include <stb/stb_image.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Item #53: sim textures in rendering. Run it: in main.cpp, #include "SimTextureTest.h" and
// call SimTextureTest().
//
// The engine's sample of a GPU simulation drawn on screen, and its test:
// - LEFT half: a 64 x 48 heat grid diffusing on the GPU (sim_diffuse.comp, two R32F
//   textures, ping-pong: A -> B -> A each frame). A hot square is uploaded at the start and a
//   hotter spot at step 20 (Compute::WriteTexture). It is drawn by a quad with a material
//   that samples the heat texture (Material::SetTexture, sim_view.frag: green = heat).
//   Every step is read back (Compute::ReadTexture) and checked against the same diffusion
//   run on the CPU.
// - RIGHT half: two GPU particle pools spawned at the same x. RED rides a wind texture that a
//   compute shader fills (sim_wind.comp, rightward), given with SetGpuParticleWindTexture:
//   it streaks right. BLUE has no wind: a dot.
// - An ImGui window "Sim textures" shows both textures with Compute::DebugView (dev builds;
//   hovering shows values, "Auto" fits the range).
// After 60 steps and 1.5 s it takes a screenshot (sim_texture_test.png, next to the exe),
// checks the heat drawn on screen against the CPU's, the particles' drift, logs PASS/FAIL
// and closes by itself (see logfile.txt). Pass `keepOpen` to leave the scene running.

namespace SimTextureTests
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

	struct SimTextureTestSys : public SandCastle::System
	{
		static constexpr const char* kShot = "sim_texture_test.png";
		static constexpr uint32_t W = 64;
		static constexpr uint32_t H = 48;
		static constexpr int kSteps = 60;
		static constexpr int kSpotStep = 20;
		static constexpr float kK = 0.2f;
		//The hot square (value 1) at the start, and the spot (value 2) uploaded at step 20.
		static constexpr uint32_t SQX = 28, SQY = 20, SQS = 8;
		static constexpr uint32_t SPX = 8, SPY = 8, SPS = 4;

		bool keepOpen = false;

		SandCastle::ComputeShader* diffuse = nullptr;
		SandCastle::ComputeShader* windShader = nullptr;
		SandCastle::ComputeTexture heatA, heatB, wind;
		SandCastle::Material* material = nullptr;
		SandCastle::GpuParticleSystemId red = 0, blue = 0;
		SandCastle::Rect simRect;
		SandCastle::Vec2f redOrigin, blueOrigin;
		float left = 0.f, bottom = 0.f, top = 0.f, viewW = 0.f, viewH = 0.f;
		float size = 0.1f;

		//The CPU's copy of the diffusion, every step's field kept (tag = step).
		std::vector<std::vector<float>> reference;
		int step = 0;
		double elapsed = 0.;
		uint64_t lastTag = 0;
		int readbacks = 0;
		bool readbacksRight = true;
		float worstError = 0.f;
		bool shotAsked = false;
		bool done = false;
		int debugViews = 0;

		int GetUsedMethod() override { return Updt | ImGui; }

		static void Diffuse(std::vector<float>& field)
		{
			std::vector<float> out(field.size());
			auto at = [&](int x, int y, float c)
				{
					if (x < 0 || y < 0 || x >= (int)W || y >= (int)H)
						return c;
					return field[(size_t)y * W + x];
				};
			for (int y = 0; y < (int)H; y++)
			{
				for (int x = 0; x < (int)W; x++)
				{
					float c = field[(size_t)y * W + x];
					float s = at(x + 1, y, c) + at(x - 1, y, c) + at(x, y + 1, c) + at(x, y - 1, c);
					out[(size_t)y * W + x] = c + kK * (s - 4.f * c);
				}
			}
			field.swap(out);
		}

		void Start() override
		{
			using namespace SandCastle;
			//The visible world, from the window's corners.
			Vec2i win = Window::GetSize();
			Vec2u winU = { (unsigned)win.x, (unsigned)win.y };
			Vec3f a = Camera::main->ScreenToWorld(Vec2f(0.f, 0.f), winU);
			Vec3f b = Camera::main->ScreenToWorld(Vec2f((float)win.x, (float)win.y), winU);
			left = std::min(a.x, b.x);
			bottom = std::min(a.y, b.y);
			top = std::max(a.y, b.y);
			viewW = std::max(a.x, b.x) - left;
			viewH = top - bottom;
			size = viewH * 0.04f;

			diffuse = Assets::Get<ComputeShader>("sim_diffuse.comp");
			windShader = Assets::Get<ComputeShader>("sim_wind.comp");
			Check(diffuse->IsCompiled() && windShader->IsCompiled(), "the sample's compute shaders compiled");

			//The heat grid: nearest filtering, so the screen shows each cell's exact value.
			heatA = Compute::CreateTexture(W, H, ComputeFormat::R32F, "heat A");
			heatB = Compute::CreateTexture(W, H, ComputeFormat::R32F, "heat B");
			std::vector<float> field((size_t)W * H, 0.f);
			for (uint32_t y = SQY; y < SQY + SQS; y++)
				for (uint32_t x = SQX; x < SQX + SQS; x++)
					field[(size_t)y * W + x] = 1.f;
			Compute::WriteTexture(heatA, field.data());
			reference.push_back(field); //step 0

			//The heat grid fills the left half, 4:3, centred vertically, 5% margins.
			const float gw = viewW * 0.45f;
			const float gh = gw * (float)H / (float)W;
			simRect = Rect(left + viewW * 0.025f, bottom + viewH * 0.5f + gh * 0.5f, gw, gh);
			Shader* view = Assets::Get<Shader>("sim_view.shader");
			material = Renderer2D::CreateMaterial(view);
			Check(material->SetTexture(heatA, "uHeat"), "Material::SetTexture binds a compute texture to a sampler");
			Check(material->GetTexture("uHeat") == heatA, "Material::GetTexture gives it back");
			material->SetVec4f("uSimRect", Vec4f(simRect.left, simRect.Bottom(), 1.f / simRect.width, 1.f / simRect.height));
			//A quad a bit larger than the grid (black around it).
			Entity quad = Entity::CreateSprite("square.png_0_0");
			quad.gtr()->SetPosition(simRect.left + gw * 0.5f, simRect.Bottom() + gh * 0.5f, 0.f);
			quad.gtr()->SetScale(gw * 1.04f, gh * 1.04f);
			quad.Get<SpriteRender>()->SetMaterial(material->GetID());

			//The wind: a compute shader fills it once; rightward at 40% of the view per second
			//over the right half. Linear, so particles glide between cells.
			wind = Compute::CreateTexture(8, 8, ComputeFormat::RG16F, "wind", ComputeFilter::Linear);
			Compute::Dispatch(ComputeDispatch(windShader).Threads(8, 8)
				.Image(0, wind, ComputeAccess::Write)
				.Set("uSize", Vec2i(8, 8)).Set("uWind", Vec2f(viewW * 0.4f, 0.f)));

			LayerID layer = Renderer2D::AddLayer("sim particles");
			GpuParticleSystemDesc desc;
			desc.capacity = 1024;
			desc.layer = layer;
			desc.sprite = Assets::Get<Sprite>("square.png_0_0");
			red = Renderer2D::CreateGpuParticleSystem(desc);
			blue = Renderer2D::CreateGpuParticleSystem(desc);
			redOrigin = Vec2f(left + viewW * 0.6f, bottom + viewH * 0.65f);
			blueOrigin = Vec2f(left + viewW * 0.6f, bottom + viewH * 0.35f);
			Renderer2D::SetGpuParticleWindTexture(red, wind, Rect(left + viewW * 0.5f, top, viewW * 0.5f, viewH));
		}

		void Update() override
		{
			using namespace SandCastle;
			elapsed += Time::Delta();
			CheckReadbacks();

			static const Color colors[2] = { Color(255, 0, 0, 255), Color(0, 0, 255, 255) };
			const Vec2f origins[2] = { redOrigin, blueOrigin };
			const GpuParticleSystemId pools[2] = { red, blue };
			for (int i = 0; i < 2; i++)
			{
				GpuParticleSpawn p;
				p.pos = Vec3f(origins[i].x, origins[i].y, 0.f);
				p.life = 1.f;
				p.sizeStart = p.sizeEnd = size;
				p.colorStart = p.colorEnd = colors[i];
				Renderer2D::EmitGpuParticle(pools[i], p);
			}

			if (step < kSteps)
			{
				step++;
				std::vector<float> field = reference.back();
				if (step == kSpotStep)
				{
					//An upload in the middle of the run: a hotter spot, a region upload.
					float spot[SPS * SPS];
					for (float& v : spot)
						v = 2.f;
					Compute::WriteTexture(heatA, spot, SPX, SPY, SPS, SPS);
					for (uint32_t y = SPY; y < SPY + SPS; y++)
						for (uint32_t x = SPX; x < SPX + SPS; x++)
							field[(size_t)y * W + x] = 2.f;
				}
				//Two iterations, A -> B -> A: the material always samples A.
				Compute::Dispatch(ComputeDispatch(diffuse).Threads(W, H)
					.Image(0, heatA, ComputeAccess::Read).Image(1, heatB, ComputeAccess::Write)
					.Set("uSize", Vec2i((int)W, (int)H)).Set("uK", kK));
				Compute::Dispatch(ComputeDispatch(diffuse).Threads(W, H)
					.Image(0, heatB, ComputeAccess::Read).Image(1, heatA, ComputeAccess::Write)
					.Set("uSize", Vec2i((int)W, (int)H)).Set("uK", kK));
				Compute::ReadTexture(heatA, (uint64_t)step);
				Diffuse(field);
				Diffuse(field);
				reference.push_back(std::move(field));
				return;
			}
			if (done)
				return;

			if (!shotAsked)
			{
				//The last step's readback in, and the particles' streaks grown.
				if (elapsed > 1.5 && (lastTag == (uint64_t)kSteps || elapsed > 4.0))
				{
					Renderer2D::SaveScreenshot(kShot);
					shotAsked = true;
				}
				return;
			}
			if (Renderer2D::PendingScreenshots() > 0)
				return;
			Measure();
			Report();
			done = true;
			if (!keepOpen)
				Engine::Stop();
		}

		void OnImGui() override
		{
			using namespace SandCastle;
			::ImGui::SetNextWindowSize(ImVec2(360.f, 620.f), ImGuiCond_FirstUseEver);
			if (::ImGui::Begin("Sim textures"))
			{
				Compute::DebugView(heatA, "heat");
				::ImGui::Separator();
				Compute::DebugView(wind, "wind");
				debugViews++;
			}
			::ImGui::End();
		}

		void CheckReadbacks()
		{
			using namespace SandCastle;
			const ComputeReadback* rb = Compute::GetReadback(heatA);
			if (!rb || rb->tag == lastTag)
				return;
			lastTag = rb->tag;
			readbacks++;
			if (rb->tag >= reference.size() || rb->width != W || rb->height != H)
			{
				readbacksRight = false;
				return;
			}
			const std::vector<float>& ref = reference[rb->tag];
			const float* v = rb->As<float>();
			for (size_t i = 0; i < ref.size(); i++)
			{
				float e = std::abs(v[i] - ref[i]);
				worstError = std::max(worstError, e);
				if (e > 1e-4f)
					readbacksRight = false;
			}
		}

		//The heat a screenshot pixel shows (green), at the centre of cell (x, y).
		int GreenAt(const unsigned char* px, int w, int h, uint32_t x, uint32_t y) const
		{
			const float wx = simRect.left + ((float)x + 0.5f) * simRect.width / (float)W;
			const float wy = simRect.Bottom() + ((float)y + 0.5f) * simRect.height / (float)H;
			int sx = (int)((wx - left) / viewW * (float)w);
			int sy = (int)((top - wy) / viewH * (float)h); //image row 0 = the top
			sx = std::clamp(sx, 0, w - 1);
			sy = std::clamp(sy, 0, h - 1);
			return px[3 * (sy * w + sx) + 1];
		}

		void Measure()
		{
			using namespace SandCastle;
			int w = 0, h = 0, n = 0;
			unsigned char* px = stbi_load(kShot, &w, &h, &n, 3);
			Check(px != nullptr, "the screenshot was written and loads");
			if (!px)
				return;

			//The heat on screen is the final field: compare cells across the grid.
			const std::vector<float>& field = reference[kSteps];
			int compared = 0, wrong = 0;
			for (uint32_t y = 2; y < H; y += 5)
			{
				for (uint32_t x = 2; x < W; x += 5)
				{
					const float heat = std::clamp(field[(size_t)y * W + x], 0.f, 1.f);
					const int expected = (int)std::lround(heat * 255.f);
					const int got = GreenAt(px, w, h, x, y);
					compared++;
					if (std::abs(got - expected) > 4)
					{
						if (wrong < 5)
							LOG_WARN("Sim texture test: cell ({0}, {1}) shows {2}, the heat is {3} ({4}).", x, y, got, heat, expected);
						wrong++;
					}
				}
			}
			LOG_INFO("Sim texture test: {0} cells compared on screen, {1} off. Centre heat {2}, spot heat {3}.",
				compared, wrong, field[(size_t)(SQY + SQS / 2) * W + SQX + SQS / 2], field[(size_t)(SPY + 1) * W + SPX + 1]);
			Check(wrong == 0, "a material samples the compute texture: the screen shows the GPU's heat, cell by cell");
			Check(GreenAt(px, w, h, SPX + 1, SPY + 1) > GreenAt(px, w, h, W - 3, H - 3) + 20,
				"the spot uploaded at step 20 shows bottom-left (rows bottom first)");

			//Particles, right half only (the heat grid is green, the particles red and blue).
			double sum[2] = {};
			int count[2] = {};
			for (int y = 0; y < h; y++)
			{
				for (int x = w / 2; x < w; x++)
				{
					const unsigned char* c = px + 3 * (y * w + x);
					int row = -1;
					if (c[0] > 160 && c[1] < 100 && c[2] < 100) row = 0;
					else if (c[2] > 160 && c[0] < 100 && c[1] < 100) row = 1;
					if (row < 0)
						continue;
					sum[row] += x;
					count[row]++;
				}
			}
			stbi_image_free(px);
			const double meanRed = count[0] ? sum[0] / count[0] : -1.;
			const double meanBlue = count[1] ? sum[1] / count[1] : -1.;
			LOG_INFO("Sim texture test: particles' mean X (px of {0}): red (sim wind) {1}, blue (none) {2}.", w, meanRed, meanBlue);
			Check(count[0] > 0 && count[1] > 0, "both pools drew particles");
			Check(meanRed - meanBlue > w * 0.05, "SetGpuParticleWindTexture: the sim texture's wind carries particles right");
		}

		void Report()
		{
			LOG_INFO("Sim texture test: {0} readbacks checked, last tag {1}, worst error {2}.", readbacks, lastTag, worstError);
			Check(readbacks > kSteps / 2, "heat readbacks arrive (most steps)");
			Check(lastTag == (uint64_t)kSteps, "the last step's readback arrives");
			Check(readbacksRight, "every readback matches the CPU's diffusion (uploads included)");
#ifdef SC_IMGUI
			//ImGui is on by default in dev builds (unless toggled off while the test ran).
			Check(debugViews > 0, "Compute::DebugView ran in OnImGui");
#endif
			LOG_INFO("--Sim texture test suite: {0} passed, {1} failed--", passed, failed);
		}
	};
}

inline void SimTextureTest(bool keepOpen = false)
{
	using namespace SandCastle;
	using namespace SimTextureTests;

	Engine::Init();
	Window::SetClearColor(Vec4f(0, 0, 0, 1.f));
	LOG_INFO("--Sim texture test suite (#53)--");
	Systems::Push<SimTextureTestSys>()->keepOpen = keepOpen;
	Engine::Launch();
}
