#pragma once

#include <SandCastle/SandCastle.h>
#include <algorithm>
#include <mutex>
#include <vector>

// Items #72 and #73: weak-GPU costs, before and after, in one run.
// Run it: in main.cpp, #include "WeakGpuBench.h" and call WeakGpuBench(). Release (or Debug) build: the GPU profile
// and the frame clocks aren't measured in Distrib. Windowed; runs about a minute and a half, then closes by itself.
//
// Each phase settles, then measures for 2 s; the log prints each phase's result as it ends, and a table at the end
// (logfile.txt, "WeakGpuBench" lines).
//
// 1. Texture fence (Texture::SetFenceWaitOnCpu). Each frame the main thread uploads a whole 2048 x 2048 page
//    (UpdateRegion, 16 MB) and a compute dispatch (bench_texture.comp, label "bench texture") samples it, so the
//    render thread meets the upload's fence before the dispatch binds the page.
//    - "cpu wait" (before #72): the render thread blocks until the upload is done (glClientWaitSync).
//    - "gpu wait" (#72): the GPU waits (glWaitSync), the render thread goes on.
//    Logged: the render thread's own work per frame (Profiling::GetFrameClocks().renderWorkMs: the blocking wait is
//    in it), the frame time, and the GPU time of "compute bench texture".
//    Right: "gpu wait" has a lower render work time than "cpu wait" (on a fast desktop GPU the upload is quick and the
//    difference small; on a weak GPU, the Steam Deck, it's the upload's time). The frame time doesn't go up.
//
// 2. GPU particle pool (GpuParticleSystem::SetLiveSpan). One pool of capacity 262144 on layer "bench", particles
//    spawned all over the view at a steady rate, so about N are alive at once:
//    - live ~1k, ~16k, ~64k (all living 0.5 s);
//    - mixed: ~16k living 0.5 s, plus 1 spawn in 100 living 3 s (the span is then a bound: the slots spawned since
//      the oldest live particle, about 96k).
//    Each with "full gs" (before #72: update and draw cover the whole capacity, drawn through the geometry shader),
//    "span gs" (#72: only the live span, still the geometry shader; GpuParticleSystem::SetGeometryShader(true)) and
//    "span inst" (#73: the live span drawn as instanced quads, the default).
//    Logged: the GPU time of "particles bench" (update and draw), and the frame time.
//    Right: "full gs" costs about the same at every N (the capacity's cost); "span gs" grows with N and is far cheaper
//    at 1k and 16k; at 64k it's about a quarter of "full gs"; mixed sits in between. "span inst" is below "span gs" at
//    every N (by a little on a desktop NVIDIA GPU, by much more on AMD, the Steam Deck's). The picture looks the same
//    in all three (a field of small white squares, fading).
//
// No error in the log. The switches are put back as they were at the end.
namespace WeakGpuBenchNs
{
	enum class Kind { Texture, Particles };

	struct Phase
	{
		const char* name;
		Kind kind;
		bool on;              //Texture: the CPU waits (before #72). Particles: the live span (#72).
		bool gs = false;      //Particles: drawn through the geometry shader (before #73).
		float live = 0.f;     //Particles: live count aimed at (short-lived ones)
		float longShare = 0.f; //share of spawns that live kLongLife
	};

	static constexpr float kLife = 0.5f;
	static constexpr float kLongLife = 3.f;
	static constexpr int kPage = 2048;

	struct WeakGpuBenchSys : public SandCastle::System
	{
		std::vector<Phase> phases;
		size_t phase = 0;
		double phaseTime = 0.;
		bool measuring = false;

		//Main thread sums.
		double sumRenderWork = 0., sumFrame = 0.;
		int frames = 0;
		//Render thread sums (OnImGui), under the mutex.
		std::mutex mutex;
		bool gpuMeasuring = false;
		double sumGpuTexture = 0., sumGpuParticles = 0.;
		int gpuSamples = 0;
		bool gpuSupported = true;

		SandCastle::Texture* page = nullptr;
		std::vector<uint32_t> pixels;
		SandCastle::ComputeTexture out;
		SandCastle::ComputeShader* shader = nullptr;
		SandCastle::GpuParticleSystemId pool = SandCastle::GpuParticleSystemInvalid;
		double spawnAcc = 0., longAcc = 0.;
		float left = 0.f, bottom = 0.f, viewW = 1.f, viewH = 1.f;
		bool wasCpuWait = false, wasLiveSpan = true, wasGs = false;
		std::vector<std::string> table;

		int GetUsedMethod() override { return Updt | ImGui; }

		void Start() override
		{
			using namespace SandCastle;
			wasCpuWait = Texture::IsFenceWaitOnCpu();
			wasLiveSpan = GpuParticleSystem::IsLiveSpanOn();
			wasGs = GpuParticleSystem::IsGeometryShaderOn();

			phases = {
				{ "texture: cpu wait (before)", Kind::Texture, true },
				{ "texture: gpu wait (#72)", Kind::Texture, false },
				{ "particles ~1k: full gs (before)", Kind::Particles, false, true, 1000.f },
				{ "particles ~1k: span gs (#72)", Kind::Particles, true, true, 1000.f },
				{ "particles ~1k: span inst (#73)", Kind::Particles, true, false, 1000.f },
				{ "particles ~16k: full gs (before)", Kind::Particles, false, true, 16000.f },
				{ "particles ~16k: span gs (#72)", Kind::Particles, true, true, 16000.f },
				{ "particles ~16k: span inst (#73)", Kind::Particles, true, false, 16000.f },
				{ "particles ~64k: full gs (before)", Kind::Particles, false, true, 64000.f },
				{ "particles ~64k: span gs (#72)", Kind::Particles, true, true, 64000.f },
				{ "particles ~64k: span inst (#73)", Kind::Particles, true, false, 64000.f },
				{ "particles mixed: full gs (before)", Kind::Particles, false, true, 16000.f, 0.01f },
				{ "particles mixed: span gs (#72)", Kind::Particles, true, true, 16000.f, 0.01f },
				{ "particles mixed: span inst (#73)", Kind::Particles, true, false, 16000.f, 0.01f },
			};

			Vec2i win = Window::GetSize();
			Vec2u winU = { (unsigned)win.x, (unsigned)win.y };
			Vec3f a = Camera::main->ScreenToWorld(Vec2f(0.f, 0.f), winU);
			Vec3f b = Camera::main->ScreenToWorld(Vec2f((float)win.x, (float)win.y), winU);
			left = std::min(a.x, b.x);
			bottom = std::min(a.y, b.y);
			viewW = std::max(a.x, b.x) - left;
			viewH = std::max(a.y, b.y) - bottom;

			TextureImportSettings settings;
			settings.filtering = TextureFiltering::Nearest;
			settings.wrapping = TextureWrapping::Clamp;
			settings.pixelPerUnit = 1.f;
			settings.useMipmaps = false;
			settings.keepData = false;
			page = new Texture(kPage, kPage, settings);
			pixels.assign((size_t)kPage * kPage, 0xff402010u);
			out = Compute::CreateTexture(kPage, kPage, ComputeFormat::RGBA8, "bench out");
			shader = Assets::Get<ComputeShader>("bench_texture.comp");
			if (!shader || !shader->IsCompiled())
				LOG_ERROR("WeakGpuBench: bench_texture.comp didn't compile.");

			GpuParticleSystemDesc desc;
			desc.capacity = 262144;
			desc.layer = Renderer2D::AddLayer("bench");
			desc.sprite = Assets::Get<Sprite>("square.png_0_0");
			desc.blend = GpuParticleBlend::Alpha;
			pool = Renderer2D::CreateGpuParticleSystem(desc);

			StartPhase();
		}

		float Settle() const
		{
			//Long enough for the previous phase's particles to die and the profile (half-second averages) to follow.
			return phases[phase].kind == Kind::Texture ? 1.5f : 1.f + kLongLife;
		}

		void StartPhase()
		{
			using namespace SandCastle;
			const Phase& p = phases[phase];
			if (p.kind == Kind::Texture)
				Texture::SetFenceWaitOnCpu(p.on);
			else
			{
				Texture::SetFenceWaitOnCpu(wasCpuWait);
				GpuParticleSystem::SetLiveSpan(p.on);
				GpuParticleSystem::SetGeometryShader(p.gs);
			}
			phaseTime = 0.;
			measuring = false;
			sumRenderWork = sumFrame = 0.;
			frames = 0;
			std::lock_guard<std::mutex> lock(mutex);
			gpuMeasuring = false;
			sumGpuTexture = sumGpuParticles = 0.;
			gpuSamples = 0;
			LOG_INFO("WeakGpuBench: " + String(p.name));
		}

		void Update() override
		{
			using namespace SandCastle;
			const Phase& p = phases[phase];
			const float dt = (float)Time::UnscaledDelta();
			phaseTime += dt;

			if (p.kind == Kind::Texture)
			{
				//A new colour each frame, so the upload is real work.
				const uint32_t c = 0xff000000u | (uint32_t)Random::Range(0, 0xffffff);
				std::fill(pixels.begin(), pixels.end(), c);
				page->UpdateRegion(0, 0, kPage, kPage, pixels.data());
				if (shader && shader->IsCompiled())
					Compute::Dispatch(ComputeDispatch(shader).Threads(kPage, kPage)
						.Sampler(0, page).Image(0, out, ComputeAccess::Write)
						.Set("uSize", Vec2i(kPage, kPage)).Label("bench texture"));
			}
			else
				Spawn(p, dt);

			if (!measuring && phaseTime >= Settle())
			{
				measuring = true;
				std::lock_guard<std::mutex> lock(mutex);
				gpuMeasuring = true;
			}
			if (measuring)
			{
				sumRenderWork += Profiling::GetFrameClocks().renderWorkMs;
				sumFrame += dt * 1000.0;
				frames++;
			}
			if (phaseTime >= Settle() + 2.0)
				EndPhase();
		}

		void Spawn(const Phase& p, float dt)
		{
			using namespace SandCastle;
			spawnAcc += (double)p.live / kLife * dt;
			const float size = viewH * 0.006f;
			auto emit = [&](float life)
			{
				GpuParticleSpawn s;
				s.pos = Vec3f(left + viewW * Random::Range(0.f, 1.f), bottom + viewH * Random::Range(0.f, 1.f), 0.f);
				s.velocity = Vec2f(Random::Range(-1.f, 1.f), Random::Range(-1.f, 1.f)) * (viewH * 0.02f);
				s.life = life;
				s.sizeStart = size;
				s.sizeEnd = size * 0.5f;
				s.colorStart = Color(255, 255, 255, 200);
				s.colorEnd = Color(255, 255, 255, 0);
				Renderer2D::EmitGpuParticle(pool, s);
			};
			while (spawnAcc >= 1.0)
			{
				spawnAcc -= 1.0;
				longAcc += p.longShare;
				if (longAcc >= 1.0)
				{
					longAcc -= 1.0;
					emit(kLongLife);
				}
				else
					emit(kLife);
			}
		}

		void OnImGui() override
		{
			using namespace SandCastle;
			const GpuProfiler::Profile& profile = Renderer2D::GetGpuProfile();
			std::lock_guard<std::mutex> lock(mutex);
			gpuSupported = profile.supported;
			if (!gpuMeasuring || profile.frames == 0)
				return;
			for (auto& s : profile.sections)
			{
				if (s.label == "compute bench texture")
					sumGpuTexture += s.ms;
				else if (s.label == "particles bench")
					sumGpuParticles += s.ms;
			}
			gpuSamples++;
		}

		void EndPhase()
		{
			using namespace SandCastle;
			const Phase& p = phases[phase];
			double gpuTexture = 0., gpuParticles = 0.;
			{
				std::lock_guard<std::mutex> lock(mutex);
				gpuMeasuring = false;
				if (gpuSamples)
				{
					gpuTexture = sumGpuTexture / gpuSamples;
					gpuParticles = sumGpuParticles / gpuSamples;
				}
			}
			const double renderWork = frames ? sumRenderWork / frames : 0.;
			const double frame = frames ? sumFrame / frames : 0.;
			char line[256];
			if (p.kind == Kind::Texture)
				snprintf(line, sizeof(line), "%-34s render work %7.3f ms, frame %7.3f ms, GPU compute bench texture %7.3f ms",
					p.name, renderWork, frame, gpuTexture);
			else
				snprintf(line, sizeof(line), "%-34s GPU particles bench %7.3f ms, frame %7.3f ms, render work %7.3f ms",
					p.name, gpuParticles, frame, renderWork);
			LOG_INFO("WeakGpuBench: " + String(line));
			table.push_back(line);

			phase++;
			if (phase < phases.size())
			{
				StartPhase();
				return;
			}
			if (!gpuSupported)
				LOG_WARN("WeakGpuBench: the driver has no timestamp counter, the GPU times read 0.");
			LOG_INFO("WeakGpuBench: results (#72 and #73, before and after)");
			for (auto& l : table)
				LOG_INFO("WeakGpuBench: " + l);
			Texture::SetFenceWaitOnCpu(wasCpuWait);
			GpuParticleSystem::SetLiveSpan(wasLiveSpan);
			GpuParticleSystem::SetGeometryShader(wasGs);
			Engine::Stop();
		}
	};
}

inline void WeakGpuBench()
{
	using namespace SandCastle;
	Engine::Init();
	Window::SetClearColor(Vec4f(0.1f, 0.1f, 0.12f, 1.f));
	LOG_INFO("--WeakGpuBench (#72, #73)--");
	Systems::Push<WeakGpuBenchNs::WeakGpuBenchSys>();
	Engine::Launch();
}
