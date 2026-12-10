#pragma once

#include <SandCastle/SandCastle.h>
#include <vector>

// Item #60: an indirect compute dispatch (ComputeDispatch::Indirect), its group counts read on
// the GPU from a buffer an earlier dispatch of the same frame wrote. Run it: in main.cpp,
// #include "IndirectDispatchTest.h" and call IndirectDispatchTest().
//
// Every step, four dispatches (indirect_count.comp, indirect_work.comp, 64 x 1 x 1 groups):
//   A  clears the outputs and picks the step's live count on the GPU (0 every 10th step, else
//      (step * 37) % 900 + 1), writes ceil(count / 64), 1, 1 into `args` at byte offset 16;
//   B  Indirect(args, 16), labelled "liquid": counts its invocations, the live ones write i * 3 + step;
//   C  writes (step % 5 + 1, 2, 1) into `args2` at offset 0, with NoBarrier (the engine's own
//      command barrier before an indirect dispatch must cover it);
//   D  Indirect(args2), labelled "liquid": counts its invocations.
// The state and both argument buffers are read back, tagged with the step. It checks, for
// every readback that arrives:
// - B ran exactly ceil(count / 64) * 64 invocations (0 when the count is 0: nothing ran), the
//   live entries hold i * 3 + step, the rest the clear's sentinel;
// - D ran (step % 5 + 1) * 2 * 64 invocations (a 2D group count, after a NoBarrier writer);
// - args' first 16 bytes and last 4 stay 0: the counts were read at the offset;
// - a buffer too small for 12 bytes at the offset, an offset not a multiple of 4 and an invalid
//   buffer are refused at Dispatch, each with one error logged (3 errors expected in the log);
// - in dev builds with ImGui on, the GPU profile lists "compute liquid" (labels work).
// Then it logs PASS/FAIL and closes by itself (see logfile.txt).

namespace IndirectDispatchTests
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

	struct IndirectDispatchTestSys : public SandCastle::System
	{
		static constexpr uint32_t kCapacity = 1000;
		static constexpr uint32_t kHeader = 4; //ran, count, ran2, pad
		static constexpr int kSteps = 60;

		SandCastle::ComputeShader* countShader = nullptr;
		SandCastle::ComputeShader* workShader = nullptr;
		SandCastle::ComputeBuffer state, args, args2, small;
		int step = 0;
		double tail = 0.;

		uint64_t lastTag = 0;
		uint64_t lastArgsTag = 0;
		uint64_t lastArgs2Tag = 0;
		int checked = 0;
		int zeroCountsChecked = 0;
		bool countsRight = true;
		bool ranRight = true;
		bool outRight = true;
		bool ran2Right = true;
		bool argsRight = true;
		bool args2Right = true;
		bool refusedRight = false;
		bool labelListed = false;

		int GetUsedMethod() override { return Updt | ImGui; }

		static uint32_t CountAt(uint64_t s)
		{
			return s % 10 == 0 ? 0u : (uint32_t)((s * 37) % 900 + 1);
		}

		void Start() override
		{
			using namespace SandCastle;
			Check(Assets::HasComputeShader("indirect_count.comp") && Assets::HasComputeShader("indirect_work.comp"),
				"the .comp assets were loaded");
			countShader = Assets::Get<ComputeShader>("indirect_count.comp");
			workShader = Assets::Get<ComputeShader>("indirect_work.comp");
			Check(countShader->IsCompiled() && workShader->IsCompiled(), "both shaders compiled");

			state = Compute::CreateBuffer((kHeader + kCapacity) * sizeof(uint32_t), "indirect state");
			args = Compute::CreateBuffer(32, "indirect args");
			args2 = Compute::CreateBuffer(12, "indirect args 2");
			small = Compute::CreateBuffer(32, "indirect small");

			//Refused at Dispatch, one error each.
			const int errorsBefore = Log::ErrorCount();
			Compute::Dispatch(ComputeDispatch(workShader).Indirect(small, 24).Buffer(0, state)); //24 + 12 > 32
			Compute::Dispatch(ComputeDispatch(workShader).Indirect(small, 2).Buffer(0, state)); //not a multiple of 4
			Compute::Dispatch(ComputeDispatch(workShader).Indirect(ComputeBuffer{}).Buffer(0, state)); //no buffer
			const int errors = Log::ErrorCount() - errorsBefore;
#ifdef SANDCASTLE_DISTRIB
			refusedRight = true; //the count is compiled out
#else
			refusedRight = errors == 3;
#endif
			LOG_INFO("Indirect dispatch test: the 3 errors just above are expected.");
		}

		void Update() override
		{
			using namespace SandCastle;
			CheckReadbacks();
			if (step < kSteps)
			{
				step++;
				const uint32_t s = (uint32_t)step;
				Compute::Dispatch(ComputeDispatch(countShader).Threads(kCapacity)
					.Buffer(0, state).Buffer(1, args)
					.Set("uStep", s).Set("uMode", 0u).Set("uCapacity", kCapacity));
				Compute::Dispatch(ComputeDispatch(workShader).Indirect(args, 16)
					.Buffer(0, state).Set("uStep", s).Set("uMode", 0u).Label("liquid"));
				Compute::Dispatch(ComputeDispatch(countShader).Groups(1)
					.Buffer(0, state).Buffer(1, args2)
					.Set("uStep", s).Set("uMode", 1u).Set("uCapacity", kCapacity).NoBarrier());
				Compute::Dispatch(ComputeDispatch(workShader).Indirect(args2)
					.Buffer(0, state).Set("uStep", s).Set("uMode", 1u).Label("liquid"));
				Compute::ReadBuffer(state, s);
				Compute::ReadBuffer(args, s);
				Compute::ReadBuffer(args2, s);
				return;
			}
			tail += Time::Delta();
			if (lastTag < (uint64_t)kSteps && tail < 2.0)
				return;
			Report();
			Engine::Stop();
		}

		void OnImGui() override
		{
			using namespace SandCastle;
			const GpuProfiler::Profile& profile = Renderer2D::GetGpuProfile();
			for (auto& section : profile.sections)
				if (section.label == "compute liquid" && section.within)
					labelListed = true;
		}

		void CheckReadbacks()
		{
			using namespace SandCastle;
			if (const ComputeReadback* rb = Compute::GetReadback(state); rb && rb->tag != lastTag)
			{
				lastTag = rb->tag;
				checked++;
				const uint32_t* v = rb->As<uint32_t>();
				const uint32_t count = CountAt(rb->tag);
				if (count == 0)
					zeroCountsChecked++;
				if (v[1] != count)
				{
					countsRight = false;
					LOG_ERROR("Indirect test: step {0} count {1}, expected {2}.", rb->tag, v[1], count);
				}
				if (v[0] != (count + 63) / 64 * 64)
				{
					ranRight = false;
					LOG_ERROR("Indirect test: step {0} ran {1} invocations for a count of {2}.", rb->tag, v[0], count);
				}
				const uint32_t ran2 = (uint32_t)(rb->tag % 5 + 1) * 2 * 64;
				if (v[2] != ran2)
				{
					ran2Right = false;
					LOG_ERROR("Indirect test: step {0} ran2 {1}, expected {2}.", rb->tag, v[2], ran2);
				}
				for (uint32_t i = 0; i < kCapacity; i++)
				{
					const uint32_t expected = i < count ? i * 3 + (uint32_t)rb->tag : 0xFFFFFFFFu;
					if (v[kHeader + i] != expected)
					{
						outRight = false;
						LOG_ERROR("Indirect test: step {0} out[{1}] = {2}, expected {3}.", rb->tag, i, v[kHeader + i], expected);
						break;
					}
				}
			}
			if (const ComputeReadback* rb = Compute::GetReadback(args); rb && rb->tag != lastArgsTag)
			{
				lastArgsTag = rb->tag;
				const uint32_t* a = rb->As<uint32_t>();
				const uint32_t count = CountAt(rb->tag);
				const uint32_t expected[8] = { 0, 0, 0, 0, (count + 63) / 64, 1, 1, 0 };
				for (int i = 0; i < 8; i++)
					if (a[i] != expected[i])
						argsRight = false;
			}
			if (const ComputeReadback* rb = Compute::GetReadback(args2); rb && rb->tag != lastArgs2Tag)
			{
				lastArgs2Tag = rb->tag;
				const uint32_t* a = rb->As<uint32_t>();
				if (a[0] != (uint32_t)(rb->tag % 5 + 1) || a[1] != 2 || a[2] != 1)
					args2Right = false;
			}
		}

		void Report()
		{
			using namespace SandCastle;
			LOG_INFO("Indirect dispatch test: {0} readbacks checked ({1} with a count of 0), last tag {2}.",
				checked, zeroCountsChecked, lastTag);
			Check(refusedRight, "a too small buffer, an unaligned offset and an invalid buffer are refused (3 errors)");
			Check(checked > kSteps / 2, "readbacks arrive (most steps)");
			Check(lastTag == (uint64_t)kSteps, "the last step's readback arrives");
			Check(zeroCountsChecked > 0, "steps with a live count of 0 were checked");
			Check(countsRight, "the count picked on the GPU is the expected one");
			Check(ranRight, "the indirect dispatch ran ceil(count / 64) groups (none for 0)");
			Check(outRight, "live entries hold i * 3 + step, the rest the clear's sentinel");
			Check(ran2Right, "a 2D indirect dispatch after a NoBarrier writer ran its groups");
			Check(argsRight, "the counts sit at byte offset 16, the rest of the buffer stays 0");
			Check(args2Right, "the second argument buffer holds its counts");
#if defined(SC_IMGUI) && !defined(SANDCASTLE_DISTRIB)
			Check(labelListed, "the GPU profile lists \"compute liquid\" (labelled indirect dispatches)");
#endif
			LOG_INFO("--Indirect dispatch test suite: {0} passed, {1} failed--", passed, failed);
		}
	};
}

inline void IndirectDispatchTest()
{
	using namespace SandCastle;
	using namespace IndirectDispatchTests;

	Engine::Init();
	LOG_INFO("--Indirect dispatch test suite (#60)--");
	Systems::Push<IndirectDispatchTestSys>();
	Engine::Launch();
}
