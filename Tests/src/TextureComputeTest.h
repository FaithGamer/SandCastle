#pragma once

#include <SandCastle/SandCastle.h>
#include <stb/stb_image.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Item #58: a compute dispatch writes an engine Texture that a sprite draws (no copy), and
// readbacks of a compute texture's rect. Run it: in main.cpp, #include "TextureComputeTest.h"
// and call TextureComputeTest().
//
// - `page`: an empty 64 x 64 Texture (like an atlas page: nearest, no mipmaps), filled blue
//   by UpdateRegion at the start. Every step texture_paint.comp binds it as an rgba8 image
//   (ComputeDispatch::Image with the Texture*) and paints the rect x 16..47, y 8..23 (bottom
//   rows) (1, step / 255, 0, 1), loading and storing the rest as it is. A quad draws `page`
//   (its GL id, as a sprite would) in the middle of the window every frame.
// - `mipPage`: the same with mipmaps on, painted all over: its mip chain must follow.
// - texture_sample.comp samples both Textures (ComputeDispatch::Sampler with the Texture*) into
//   RGBA32F compute textures: `out` (page, level 0) and `outMip` (mipPage, level 1).
// - Each step, only a rect of `out` is read back: x 12..51, y 20..25 (40 x 6 texels, crossing
//   the painted rect's top and side edges), Compute::ReadTexture with a rect. Checked: its
//   x / y / width / height and bytes, and every texel (red with green = the step where painted,
//   blue where the upload was left). `outMip` is read whole: red all over (the regenerated mips).
// - Rect readbacks of other formats, read once: an R32UI (glReadPixels of an integer texture)
//   and an RG16F (converted to floats), against what was uploaded.
// - A rect outside the texture is refused (one error logged, expected): nothing arrives.
// After the steps it takes a screenshot (texture_compute_test.png, next to the exe) and checks
// the quad shows red where the dispatch painted (bottom of the page) and blue above it.
// Then it logs PASS/FAIL and closes by itself (see logfile.txt).

namespace TextureComputeTests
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

	struct TextureComputeTestSys : public SandCastle::System
	{
		static constexpr const char* kShot = "texture_compute_test.png";
		static constexpr int N = 64;
		static constexpr int kSteps = 30;
		//The painted rect of `page`, in texels (bottom row 0), [min, max).
		static constexpr int PX0 = 16, PX1 = 48, PY0 = 8, PY1 = 24;
		//The rect of `out` read back each step.
		static constexpr uint32_t RX = 12, RY = 20, RW = 40, RH = 6;
		//The other formats' textures and the rect read of them.
		static constexpr uint32_t FW = 16, FH = 16;
		static constexpr uint32_t FX = 3, FY = 5, FRW = 4, FRH = 2;

		SandCastle::ComputeShader* paint = nullptr;
		SandCastle::ComputeShader* sample = nullptr;
		SandCastle::Texture* page = nullptr;
		SandCastle::Texture* mipPage = nullptr;
		GLuint pageId = 0;
		SandCastle::ComputeTexture out, outMip, uints, halfs, never;
		LayerID layer = 0;
		float left = 0.f, bottom = 0.f, top = 0.f, viewW = 0.f, viewH = 0.f;
		float quadSize = 0.f;
		SandCastle::Vec2f centre;

		int step = 0;
		double tail = 0.;
		uint64_t lastTag = 0;
		int checked = 0;
		bool rectRight = true;
		uint64_t lastMipTag = 0;
		int mipChecked = 0;
		bool mipRight = true;
		bool uintsChecked = false, uintsRight = false;
		bool halfsChecked = false, halfsRight = false;
		bool shotAsked = false;

		int GetUsedMethod() override { return Updt; }

		static float Green(uint64_t step) { return (float)step / 255.f; }

		void Start() override
		{
			using namespace SandCastle;
			Vec2i win = Window::GetSize();
			Vec2u winU = { (unsigned)win.x, (unsigned)win.y };
			Vec3f a = Camera::main->ScreenToWorld(Vec2f(0.f, 0.f), winU);
			Vec3f b = Camera::main->ScreenToWorld(Vec2f((float)win.x, (float)win.y), winU);
			left = std::min(a.x, b.x);
			bottom = std::min(a.y, b.y);
			top = std::max(a.y, b.y);
			viewW = std::max(a.x, b.x) - left;
			viewH = top - bottom;
			quadSize = viewH * 0.8f;
			centre = Vec2f(left + viewW * 0.5f, bottom + viewH * 0.5f);

			paint = Assets::Get<ComputeShader>("texture_paint.comp");
			sample = Assets::Get<ComputeShader>("texture_sample.comp");
			Check(paint->IsCompiled() && sample->IsCompiled(), "texture_paint.comp and texture_sample.comp compiled");

			//An atlas page: nearest, clamp, no mipmaps, nothing kept on the CPU.
			TextureImportSettings settings;
			settings.filtering = TextureFiltering::Nearest;
			settings.wrapping = TextureWrapping::Clamp;
			settings.pixelPerUnit = 1.f;
			settings.useMipmaps = false;
			settings.keepData = false;
			page = new Texture(N, N, settings);
			settings.useMipmaps = true;
			mipPage = new Texture(N, N, settings);
			pageId = page->GetId();
			std::vector<uint8_t> blue((size_t)N * N * 4);
			for (size_t i = 0; i < blue.size(); i += 4)
			{
				blue[i] = 0;
				blue[i + 1] = 0;
				blue[i + 2] = 255;
				blue[i + 3] = 255;
			}
			//On the main thread's context: lands before the first dispatch runs.
			page->UpdateRegion(0, 0, N, N, blue.data());
			mipPage->UpdateRegion(0, 0, N, N, blue.data());

			out = Compute::CreateTexture(N, N, ComputeFormat::RGBA32F, "page copy");
			outMip = Compute::CreateTexture(N / 2, N / 2, ComputeFormat::RGBA32F, "mip page level 1");

			//Other formats, uploaded, then a rect of each read back.
			uints = Compute::CreateTexture(FW, FH, ComputeFormat::R32UI, "rect read R32UI");
			halfs = Compute::CreateTexture(FW, FH, ComputeFormat::RG16F, "rect read RG16F");
			std::vector<uint32_t> u((size_t)FW * FH);
			std::vector<float> h((size_t)FW * FH * 2);
			for (uint32_t y = 0; y < FH; y++)
			{
				for (uint32_t x = 0; x < FW; x++)
				{
					u[(size_t)y * FW + x] = y * 1000 + x;
					h[((size_t)y * FW + x) * 2] = (float)x * 0.5f;
					h[((size_t)y * FW + x) * 2 + 1] = -(float)y;
				}
			}
			Compute::WriteTexture(uints, u.data());
			Compute::WriteTexture(halfs, h.data());
			Compute::ReadTexture(uints, 1, FX, FY, FRW, FRH);
			Compute::ReadTexture(halfs, 1, FX, FY, FRW, FRH);

			//Outside the texture: refused (one error logged, expected), nothing ever arrives.
			never = Compute::CreateTexture(FW, FH, ComputeFormat::R32F, "never read");
			LOG_INFO("Texture compute test: the next error (a rect outside the texture) is expected.");
			Compute::ReadTexture(never, 1, FW - 2, 0, 4, 1);

			layer = Renderer2D::AddLayer("texture compute");
		}

		void PushPage()
		{
			using namespace SandCastle;
			QuadRenderData q;
			q.type = 1;
			q.pos = Vec3f(centre.x, centre.y, 0.f);
			q.orgX = 0.f;
			q.orgY = 0.f;
			q.uvs = Vec4f(0.f, 0.f, 1.f, 1.f);
			q.size = Vec2f(quadSize, quadSize);
			q.rotation = 0.f;
			q.textureID = page->GetId(); //the very texture the dispatch writes: no copy
			q.layerID = layer;
			q.materialID = Renderer2D::GetDefaultQuadMaterial()->GetID();
			q.color = Color(255, 255, 255, 255);
			Renderer2D::Instance()->PushQuad(std::move(q));
		}

		void Update() override
		{
			using namespace SandCastle;
			CheckReadbacks();
			PushPage();

			if (step < kSteps)
			{
				step++;
				Compute::Dispatch(ComputeDispatch(paint).Threads(N, N)
					.Image(0, page, ComputeAccess::ReadWrite).Image(1, mipPage, ComputeAccess::Write)
					.Set("uSize", Vec2i(N, N)).Set("uRectMin", Vec2i(PX0, PY0)).Set("uRectMax", Vec2i(PX1, PY1))
					.Set("uGreen", Green((uint64_t)step)));
				Compute::Dispatch(ComputeDispatch(sample).Threads(N, N)
					.Sampler(0, page).Sampler(1, mipPage)
					.Image(0, out, ComputeAccess::Write).Image(1, outMip, ComputeAccess::Write)
					.Set("uSize", Vec2i(N, N)));
				Compute::ReadTexture(out, (uint64_t)step, RX, RY, RW, RH);
				Compute::ReadTexture(outMip, (uint64_t)step);
				return;
			}

			tail += Time::Delta();
			if (!shotAsked)
			{
				if (tail > 1.0 && (lastTag == (uint64_t)kSteps || tail > 4.0))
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
			Engine::Stop();
		}

		static bool Near(float a, float b) { return std::abs(a - b) < 0.6f / 255.f; }

		void CheckReadbacks()
		{
			using namespace SandCastle;
			if (!uintsChecked)
			{
				if (const ComputeReadback* rb = Compute::GetReadback(uints))
				{
					uintsChecked = true;
					uintsRight = rb->x == FX && rb->y == FY && rb->width == FRW && rb->height == FRH
						&& rb->bytes == (size_t)FRW * FRH * 4 && rb->format == ComputeFormat::R32UI;
					for (uint32_t j = 0; uintsRight && j < FRH; j++)
						for (uint32_t i = 0; uintsRight && i < FRW; i++)
							uintsRight = rb->As<uint32_t>()[j * FRW + i] == (FY + j) * 1000 + FX + i;
				}
			}
			if (!halfsChecked)
			{
				if (const ComputeReadback* rb = Compute::GetReadback(halfs))
				{
					halfsChecked = true;
					halfsRight = rb->x == FX && rb->y == FY && rb->width == FRW && rb->height == FRH
						&& rb->bytes == (size_t)FRW * FRH * 8 && rb->format == ComputeFormat::RG16F;
					for (uint32_t j = 0; halfsRight && j < FRH; j++)
					{
						for (uint32_t i = 0; halfsRight && i < FRW; i++)
						{
							const float* t = rb->As<float>() + ((size_t)j * FRW + i) * 2;
							halfsRight = t[0] == (float)(FX + i) * 0.5f && t[1] == -(float)(FY + j);
						}
					}
				}
			}

			if (const ComputeReadback* rb = Compute::GetReadback(outMip); rb && rb->tag != lastMipTag)
			{
				lastMipTag = rb->tag;
				mipChecked++;
				bool right = rb->width == (uint32_t)N / 2 && rb->height == (uint32_t)N / 2;
				for (size_t i = 0; right && i < rb->Count<float>(); i += 4)
				{
					const float* t = rb->As<float>() + i;
					right = Near(t[0], 1.f) && Near(t[1], Green(rb->tag)) && Near(t[2], 0.f) && Near(t[3], 1.f);
					if (!right)
						LOG_ERROR("Texture compute test: mip level 1 texel {0} (tag {1}) = ({2}, {3}, {4}, {5}).",
							i / 4, rb->tag, t[0], t[1], t[2], t[3]);
				}
				if (!right)
					mipRight = false;
			}

			const ComputeReadback* rb = Compute::GetReadback(out);
			if (!rb || rb->tag == lastTag)
				return;
			lastTag = rb->tag;
			checked++;
			bool right = rb->x == RX && rb->y == RY && rb->width == RW && rb->height == RH
				&& rb->bytes == (size_t)RW * RH * 16 && rb->format == ComputeFormat::RGBA32F;
			if (!right)
				LOG_ERROR("Texture compute test: rect readback {0}: at ({1}, {2}), {3} x {4}, {5} bytes.",
					rb->tag, rb->x, rb->y, rb->width, rb->height, rb->bytes);
			for (uint32_t j = 0; right && j < RH; j++)
			{
				for (uint32_t i = 0; right && i < RW; i++)
				{
					const int x = (int)(RX + i), y = (int)(RY + j);
					const bool painted = x >= PX0 && x < PX1 && y >= PY0 && y < PY1;
					const float* t = rb->As<float>() + ((size_t)j * RW + i) * 4;
					right = painted
						? Near(t[0], 1.f) && Near(t[1], Green(rb->tag)) && Near(t[2], 0.f) && Near(t[3], 1.f)
						: Near(t[0], 0.f) && Near(t[1], 0.f) && Near(t[2], 1.f) && Near(t[3], 1.f);
					if (!right)
						LOG_ERROR("Texture compute test: tag {0}, page texel ({1}, {2}) = ({3}, {4}, {5}, {6}), {7} expected.",
							rb->tag, x, y, t[0], t[1], t[2], t[3], painted ? "painted" : "blue");
				}
			}
			if (!right)
				rectRight = false;
		}

		//The screenshot's RGB at the centre of page texel (x, y).
		const unsigned char* PixelAt(const unsigned char* px, int w, int h, int x, int y) const
		{
			const float wx = centre.x - quadSize * 0.5f + ((float)x + 0.5f) * quadSize / (float)N;
			const float wy = centre.y - quadSize * 0.5f + ((float)y + 0.5f) * quadSize / (float)N;
			int sx = (int)((wx - left) / viewW * (float)w);
			int sy = (int)((top - wy) / viewH * (float)h); //image row 0 = the top
			sx = std::clamp(sx, 0, w - 1);
			sy = std::clamp(sy, 0, h - 1);
			return px + 3 * ((size_t)sy * w + sx);
		}

		void Measure()
		{
			int w = 0, h = 0, n = 0;
			unsigned char* px = stbi_load(kShot, &w, &h, &n, 3);
			Check(px != nullptr, "the screenshot was written and loads");
			if (!px)
				return;
			//Inside the painted rect, away from its edges; and well above it (blue).
			int paintedRight = 0, blueRight = 0, compared = 0;
			for (int y = PY0 + 2; y < PY1 - 2; y += 3)
			{
				for (int x = PX0 + 2; x < PX1 - 2; x += 4)
				{
					const unsigned char* c = PixelAt(px, w, h, x, y);
					compared++;
					if (c[0] > 220 && std::abs((int)c[1] - kSteps) <= 3 && c[2] < 20)
						paintedRight++;
					else if (compared - paintedRight <= 3)
						LOG_WARN("Texture compute test: painted texel ({0}, {1}) shows ({2}, {3}, {4}).", x, y, c[0], c[1], c[2]);
					const unsigned char* d = PixelAt(px, w, h, x, N - 1 - (y - PY0));
					if (d[0] < 20 && d[1] < 20 && d[2] > 220)
						blueRight++;
				}
			}
			stbi_image_free(px);
			LOG_INFO("Texture compute test: {0} painted texels compared on screen, {1} right; {2} of their mirror rows blue.",
				compared, paintedRight, blueRight);
			Check(compared > 0 && paintedRight == compared, "a sprite draws what the dispatch painted into its Texture (red, green = the last step)");
			Check(compared > 0 && blueRight == compared, "the rest of the Texture shows the CPU's upload (blue), rows bottom first");
		}

		void Report()
		{
			using namespace SandCastle;
			LOG_INFO("Texture compute test: {0} rect readbacks checked, last tag {1}; {2} mip readbacks.", checked, lastTag, mipChecked);
			Check(page->GetId() == pageId, "the page keeps its GL texture (written in place)");
			Check(checked > kSteps / 2, "rect readbacks arrive (most steps)");
			Check(lastTag == (uint64_t)kSteps, "the last step's rect readback arrives");
			Check(rectRight, "a rect readback holds just that rect: painted texels red, the upload blue around them");
			Check(mipChecked > kSteps / 2 && mipRight, "a Texture with mipmaps written by a dispatch: level 1 follows");
			Check(uintsChecked && uintsRight, "a rect readback of an R32UI texture");
			Check(halfsChecked && halfsRight, "a rect readback of an RG16F texture, as floats");
			Check(Compute::GetReadback(never) == nullptr, "a rect outside the texture is refused");
			LOG_INFO("--Texture compute test suite: {0} passed, {1} failed--", passed, failed);
		}
	};
}

inline void TextureComputeTest()
{
	using namespace SandCastle;
	using namespace TextureComputeTests;

	Engine::Init();
	Window::SetClearColor(Vec4f(0, 0, 0, 1.f));
	LOG_INFO("--Texture compute test suite (#58)--");
	Systems::Push<TextureComputeTestSys>();
	Engine::Launch();
}
