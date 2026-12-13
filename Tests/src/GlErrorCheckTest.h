#pragma once

#include <SandCastle/SandCastle.h>
#include <spdlog/sinks/callback_sink.h>
#include <mutex>
#include <string>
#include <vector>

// Item #70: the GL error check (Renderer2D::SetGlErrorCheck, EngineSettings "gl_error_check") and
// the driver's limits in the log. Run it in Release (also works in Debug, where the GL debug
// output logs the same error too): in main.cpp, #include "GlErrorCheckTest.h" and call
// GlErrorCheckTest().
//
// Every frame it records a good dispatch of compute_test.comp (label "good") and a forced bad
// one (label "forced bad"): it sets the shader's int uniform uStep as a float, which raises
// GL_INVALID_OPERATION on every driver (glUniform1f on an int). uSize is 0 x 0, so no invocation
// touches memory. It checks, from the log lines it captures:
// - frames 0-9, check off: no "GL error" line (the error goes unseen, as in Release before #70);
// - frames 10-39, check on: exactly one line for the bad dispatch ("GL_INVALID_OPERATION ...
//   after compute dispatch 'forced bad' (shader compute_test.comp)"), logged once though it
//   repeats every frame; one line for the error the off frames left pending ("before the GL
//   error check was on"); none naming the good dispatch;
// - frames 40-49, check off again: the bad dispatch, now labelled "forced bad off", is never
//   logged.
// The driver's limits are logged at start ("GL limits:" in logfile.txt; not checked here, the
// logger isn't hooked yet then). Then it logs PASS/FAIL and closes by itself (see logfile.txt).

namespace GlErrorCheckTests
{
	static int passed = 0;
	static int failed = 0;
	static std::mutex linesLock;
	static std::vector<std::string> lines; //every "GL error" line logged, any thread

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

	inline std::vector<std::string> Lines()
	{
		std::lock_guard lock(linesLock);
		return lines;
	}

	inline int CountWith(const std::vector<std::string>& all, const char* a, const char* b = "")
	{
		int n = 0;
		for (auto& l : all)
			if (l.find(a) != std::string::npos && l.find(b) != std::string::npos)
				n++;
		return n;
	}

	struct GlErrorCheckTestSys : public SandCastle::System
	{
		static constexpr int kOnAt = 10;
		static constexpr int kOffAt = 40;
		static constexpr int kEndAt = 50;
		//Frames the render thread may lag behind the main thread before a check reads the log.
		static constexpr int kSettle = 3;

		SandCastle::ComputeShader* shader = nullptr;
		SandCastle::ComputeBuffer in, out;
		SandCastle::ComputeTexture image, source;
		int frame = 0;
		size_t linesAtOff = 0;

		int GetUsedMethod() override { return Updt; }

		void Start() override
		{
			using namespace SandCastle;
			Check(!Renderer2D::IsGlErrorCheckOn(), "the GL error check is off by default");
			shader = Assets::Get<ComputeShader>("compute_test.comp");
			Check(shader && shader->IsCompiled(), "compute_test.comp compiled");
			in = Compute::CreateBuffer(64, "gl check in");
			out = Compute::CreateBuffer(64, "gl check out");
			image = Compute::CreateTexture(1, 1, ComputeFormat::RGBA32F, "gl check image");
			source = Compute::CreateTexture(1, 1, ComputeFormat::R32F, "gl check source");
		}

		void Dispatches()
		{
			using namespace SandCastle;
			auto base = [this]()
				{
					return ComputeDispatch(shader).Groups(1).Buffer(0, in).Buffer(1, out)
						.Image(0, image, ComputeAccess::Write).Sampler(1, source).Set("uSize", Vec2i(0, 0));
				};
			Compute::Dispatch(base().Set("uStep", 1).Label("good"));
			//uStep is an int: glUniform1f on it is GL_INVALID_OPERATION.
			Compute::Dispatch(base().Set("uStep", 1.5f).Label(frame < kOffAt ? "forced bad" : "forced bad off"));
		}

		void Update() override
		{
			using namespace SandCastle;
			if (frame == kOnAt)
			{
				Check(Lines().empty(), "check off: the bad dispatch's error isn't logged");
				Renderer2D::SetGlErrorCheck(true);
				Check(Renderer2D::IsGlErrorCheckOn(), "SetGlErrorCheck(true) turns it on");
			}
			if (frame == kOffAt)
			{
				auto all = Lines();
				Check(CountWith(all, "GL_INVALID_OPERATION", "after compute dispatch 'forced bad' (shader compute_test.comp)") == 1,
					"check on: the bad dispatch's GL_INVALID_OPERATION is logged once, with its label and shader");
				Check(CountWith(all, "before the GL error check was on") == 1,
					"the error left by the frames before is logged once, as such");
				Check(CountWith(all, "'good'") == 0, "the good dispatch is never blamed");
				Renderer2D::SetGlErrorCheck(false);
				Check(!Renderer2D::IsGlErrorCheckOn(), "SetGlErrorCheck(false) turns it off");
				//Set before this frame's Process: this frame's render already runs unchecked.
				linesAtOff = all.size();
			}
			if (frame == kEndAt)
			{
				Check(Lines().size() == linesAtOff && CountWith(Lines(), "'forced bad off'") == 0,
					"check off again: nothing new logged");
				LOG_INFO("GL error check test: {0} passed, {1} failed.", passed, failed);
				Engine::Stop();
				return;
			}
			if (frame < kEndAt - kSettle)
				Dispatches();
			frame++;
		}
	};
}

inline void GlErrorCheckTest()
{
	using namespace SandCastle;
	using namespace GlErrorCheckTests;

	Engine::Init();
	LOG_INFO("--GL error check test suite (#70)--");
	//Capture the "GL error" lines (Engine::Init is done: the render thread is idle).
	auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg& msg)
		{
			std::string text(msg.payload.data(), msg.payload.size());
			if (text.find("GL error") == std::string::npos)
				return;
			std::lock_guard lock(linesLock);
			lines.push_back(text);
		});
	Log::Instance()->GetLogger()->sinks().push_back(sink);
	Systems::Push<GlErrorCheckTestSys>();
	Engine::Launch();
}
