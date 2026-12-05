#pragma once

#include <SandCastle/SandCastle.h>
#include <algorithm>
#include <cmath>

// Item #54: a compute dispatch samples an offscreen layer. Run it: in main.cpp,
// #include "LayerComputeTest.h" and call LayerComputeTest().
//
// A 64 x 48 offscreen layer (AddOffscreenLayer with a fixed size, the size of a sim grid).
// From step kShowFrom to kShowTo - 1 the test pushes a red rectangle into it, covering
// x 25%..50% and y 50%..75% of the view: texels x 16..31, y 24..35 of the layer. Every step
// it dispatches layer_sample.comp, which copies the layer texel by texel (texelFetch) into an
// RGBA32F texture and writes the layer's size (textureSize) into a buffer, and reads both
// back, tagged with the step. It checks:
// - the layer is 64 x 48 (a fixed size, not the window's) as compute sees it;
// - the dispatch of step N sees the layer as frame N - 1 drew it: tags kShowFrom + 1 to
//   kShowTo hold the rectangle (red where expected, about 16 x 12 texels, nothing in the
//   corners), every other tag holds an empty layer (0 everywhere: an offscreen layer nothing
//   drew into is cleared, also before its first draw);
// - a dispatch binding a layer that isn't offscreen (the window, 0) is skipped (its output
//   stays 0; one error is logged, expected).
// Then it logs PASS/FAIL and closes by itself (see logfile.txt).

namespace LayerComputeTests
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

	struct LayerComputeTestSys : public SandCastle::System
	{
		static constexpr uint32_t W = 64;
		static constexpr uint32_t H = 48;
		static constexpr int kSteps = 60;
		static constexpr int kShowFrom = 10;
		static constexpr int kShowTo = 30;
		//The rectangle, in layer texels (bottom row 0).
		static constexpr uint32_t RX0 = 16, RX1 = 32, RY0 = 24, RY1 = 36;

		SandCastle::ComputeShader* shader = nullptr;
		SandCastle::ComputeTexture out, bad;
		SandCastle::ComputeBuffer size, badSize;
		LayerID layer = 0;
		float left = 0.f, bottom = 0.f, viewW = 0.f, viewH = 0.f;
		int step = 0;
		double tail = 0.;

		uint64_t lastTag = 0;
		int checked = 0;
		int shownSeen = 0;
		int emptySeen = 0;
		bool contentRight = true;
		bool edgesSeen[4] = {}; //tags kShowFrom, kShowFrom + 1, kShowTo, kShowTo + 1
		bool sizeRight = false;
		bool badRight = false;

		int GetUsedMethod() override { return Updt; }

		void Start() override
		{
			using namespace SandCastle;
			Vec2i win = Window::GetSize();
			Vec2u winU = { (unsigned)win.x, (unsigned)win.y };
			Vec3f a = Camera::main->ScreenToWorld(Vec2f(0.f, 0.f), winU);
			Vec3f b = Camera::main->ScreenToWorld(Vec2f((float)win.x, (float)win.y), winU);
			left = std::min(a.x, b.x);
			bottom = std::min(a.y, b.y);
			viewW = std::max(a.x, b.x) - left;
			viewH = std::max(a.y, b.y) - bottom;

			layer = Renderer2D::AddOffscreenLayer("compute sources", 1, Vec2u(W, H));
			shader = Assets::Get<ComputeShader>("layer_sample.comp");
			Check(shader->IsCompiled(), "layer_sample.comp compiled");
			out = Compute::CreateTexture(W, H, ComputeFormat::RGBA32F, "layer copy");
			bad = Compute::CreateTexture(W, H, ComputeFormat::RGBA32F, "layer copy (window)");
			size = Compute::CreateBuffer(2 * sizeof(int32_t), "layer size");
			badSize = Compute::CreateBuffer(2 * sizeof(int32_t), "layer size (window)");
		}

		void PushRect()
		{
			using namespace SandCastle;
			QuadRenderData q;
			q.type = 1;
			//Centred (origin 0): x 25%..50%, y 50%..75% of the view.
			q.pos = Vec3f(left + viewW * 0.375f, bottom + viewH * 0.625f, 0.f);
			q.orgX = 0.f;
			q.orgY = 0.f;
			q.uvs = Vec4f(0.f, 0.f, 1.f, 1.f);
			q.size = Vec2f(viewW * 0.25f, viewH * 0.25f);
			q.rotation = 0.f;
			q.textureID = Renderer2D::GetWhiteTextureId();
			q.layerID = layer;
			q.materialID = Renderer2D::GetDefaultQuadMaterial()->GetID();
			q.color = Color(255, 0, 0, 255);
			Renderer2D::Instance()->PushQuad(std::move(q));
		}

		void Update() override
		{
			using namespace SandCastle;
			CheckReadbacks();

			if (step < kSteps)
			{
				step++;
				//Pushed now: drawn this frame, after this step's dispatch ran.
				if (step >= kShowFrom && step < kShowTo)
					PushRect();
				Compute::Dispatch(ComputeDispatch(shader).Threads(W, H)
					.Layer(0, layer).Image(0, out, ComputeAccess::Write).Buffer(0, size)
					.Set("uSize", Vec2i((int)W, (int)H)));
				Compute::ReadTexture(out, (uint64_t)step);
				if (step == 1)
					Compute::ReadBuffer(size, 1);
				if (step == 5)
				{
					//The window isn't an offscreen layer: skipped, `bad` stays 0.
					Compute::Dispatch(ComputeDispatch(shader).Threads(W, H)
						.Layer(0, 0).Image(0, bad, ComputeAccess::Write).Buffer(0, badSize)
						.Set("uSize", Vec2i((int)W, (int)H)));
					Compute::ReadTexture(bad, 5);
					Compute::ReadBuffer(badSize, 5);
				}
				return;
			}

			tail += Time::Delta();
			if (lastTag < (uint64_t)kSteps && tail < 2.0)
				return;
			Report();
			Engine::Stop();
		}

		static bool Shown(uint64_t tag)
		{
			return tag >= (uint64_t)kShowFrom + 1 && tag <= (uint64_t)kShowTo;
		}

		void CheckReadbacks()
		{
			using namespace SandCastle;
			if (const ComputeReadback* rb = Compute::GetReadback(size))
				sizeRight = rb->As<int32_t>()[0] == (int32_t)W && rb->As<int32_t>()[1] == (int32_t)H;
			const ComputeReadback* br = Compute::GetReadback(bad);
			const ComputeReadback* bs = Compute::GetReadback(badSize);
			if (br && bs)
			{
				bool zero = bs->As<int32_t>()[0] == 0 && bs->As<int32_t>()[1] == 0;
				for (size_t i = 0; zero && i < br->Count<float>(); i++)
					zero = br->As<float>()[i] == 0.f;
				badRight = zero;
			}

			const ComputeReadback* rb = Compute::GetReadback(out);
			if (!rb || rb->tag == lastTag)
				return;
			lastTag = rb->tag;
			checked++;
			const uint64_t edges[4] = { kShowFrom, kShowFrom + 1, kShowTo, kShowTo + 1 };
			for (int i = 0; i < 4; i++)
				if (rb->tag == edges[i])
					edgesSeen[i] = true;

			const float* t = rb->As<float>();
			auto at = [&](uint32_t x, uint32_t y) { return t + ((size_t)y * W + x) * 4; };
			bool right = rb->width == W && rb->height == H;
			if (Shown(rb->tag))
			{
				shownSeen++;
				//Red where the rectangle is (inside by a texel), nothing in the corners, and
				//about its area in red texels (the rasterized edges may move it by a row).
				int red = 0;
				for (uint32_t y = 0; right && y < H; y++)
				{
					for (uint32_t x = 0; x < W; x++)
					{
						const float* p = at(x, y);
						const bool isRed = p[0] > 0.9f && p[1] < 0.1f && p[2] < 0.1f && p[3] > 0.9f;
						if (isRed)
							red++;
						const bool inside = x > RX0 && x + 1 < RX1 && y > RY0 && y + 1 < RY1;
						const bool outside = x + 1 < RX0 || x > RX1 || y + 1 < RY0 || y > RY1;
						if ((inside && !isRed) || (outside && p[3] != 0.f))
						{
							right = false;
							LOG_ERROR("Layer compute test: tag {0} at ({1}, {2}) = ({3}, {4}, {5}, {6}).",
								rb->tag, x, y, p[0], p[1], p[2], p[3]);
							break;
						}
					}
				}
				const int area = (int)((RX1 - RX0) * (RY1 - RY0));
				if (right && std::abs(red - area) > (int)(RX1 - RX0 + RY1 - RY0) * 2)
				{
					right = false;
					LOG_ERROR("Layer compute test: tag {0} has {1} red texels, {2} expected.", rb->tag, red, area);
				}
			}
			else
			{
				emptySeen++;
				for (size_t i = 0; right && i < (size_t)W * H * 4; i++)
					right = t[i] == 0.f;
				if (!right)
					LOG_ERROR("Layer compute test: tag {0} should be an empty layer.", rb->tag);
			}
			if (!right)
				contentRight = false;
		}

		void Report()
		{
			LOG_INFO("Layer compute test: {0} readbacks checked ({1} with the rectangle, {2} empty), last tag {3}; "
				"edge tags seen: {4} {5} {6} {7}.", checked, shownSeen, emptySeen, lastTag,
				edgesSeen[0], edgesSeen[1], edgesSeen[2], edgesSeen[3]);
			Check(sizeRight, "compute sees the fixed-size layer at 64 x 48 (textureSize)");
			Check(checked > kSteps / 2, "readbacks of the layer copy arrive (most frames)");
			Check(shownSeen > (kShowTo - kShowFrom) / 2 && emptySeen > 10, "both the drawn and the empty layer were seen");
			Check(contentRight, "every dispatch sees the layer as the previous frame drew it (rectangle or empty)");
			Check(lastTag == (uint64_t)kSteps, "the last dispatch's readback arrives");
			Check(badRight, "a dispatch binding a layer that isn't offscreen is skipped");
			LOG_INFO("--Layer compute test suite: {0} passed, {1} failed--", passed, failed);
		}
	};
}

inline void LayerComputeTest()
{
	using namespace SandCastle;
	using namespace LayerComputeTests;

	Engine::Init();
	Window::SetClearColor(Vec4f(0, 0, 0, 1.f));
	LOG_INFO("--Layer compute test suite (#54)--");
	Systems::Push<LayerComputeTestSys>();
	Engine::Launch();
}
