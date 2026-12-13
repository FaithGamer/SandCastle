#pragma once

#include <SandCastle/SandCastle.h>
#include <chrono>
#include <string>
#include <thread>

// Item #71 (girlfriend's profiling hooks). Headless: include it in main.cpp and call ProfilingHooksTest()
// before Engine::Launch (Debug or Release). PASS/FAIL lines go to logfile.txt.
// The job run times and thread tags are checked in JobsTest; the render split and the frame clocks need a
// running frame (try them in a game: Profiling::GetFrameClocks).

namespace ProfilingHooksTests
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

	enum class Phase71 { A, B };

	struct BurnSys71
	{
		int updates = 0;
		void Update() { updates++; std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
		void Fixed() { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
		void Enter() {}
	};

	struct AirSys71
	{
		void Late() { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
	};

	inline const SandCastle::Systems::SystemProfile* Find(const std::vector<SandCastle::Systems::SystemProfile>& rows,
		const char* name)
	{
		for (auto& r : rows)
			if (r.name.find(name) != std::string::npos)
				return &r;
		return nullptr;
	}
}

inline void ProfilingHooksTest()
{
	using namespace SandCastle;
	using namespace ProfilingHooksTests;
	LOG_INFO("--Profiling hooks--");

	BurnSys71 burn;
	AirSys71 air;
	StateMachine<Phase71> machine(Phase71::A);
	machine.PushUpdate(Phase71::A, &BurnSys71::Update, &burn);
	machine.PushFixedUpdate(Phase71::A, &BurnSys71::Fixed, &burn);
	machine.PushEnter(Phase71::B, &BurnSys71::Enter, &burn);
	machine.PushLateUpdate(Phase71::A, &AirSys71::Late, &air);

	Systems::SetProfilingEnabled(false);
	machine.Update();
	Check(Systems::GetStateProfiles().empty(), "no state profiles while profiling is off");

	Systems::SetProfilingEnabled(true);
	machine.Update();
	machine.FixedUpdate();
	machine.FixedUpdate();
	machine.LateUpdate();
	auto rows = Systems::GetStateProfiles();
	const auto* b = Find(rows, "BurnSys71");
	const auto* a = Find(rows, "AirSys71");
	Check(rows.size() == 2, "one row per owner (Enter/Exit callbacks make none)");
	Check(b && b->updateMs >= 1.5f && b->lateMs == 0.f, "an owner's Update callbacks are timed under its name");
	Check(b && b->fixedMs >= 1.5f, "FixedUpdate callbacks are summed over the substeps");
	Check(a && a->lateMs >= 0.5f && a->updateMs == 0.f, "LateUpdate callbacks are timed apart");
	Check(burn.updates == 2, "the callbacks still run, profiled or not");

	machine.SetState(Phase71::B);
	Systems::SetProfilingEnabled(false);
	Check(Systems::GetStateProfiles().empty(), "profiling off: no rows");

	const Profiling::FrameClocks clocks = Profiling::GetFrameClocks();
	Check(clocks.mainFrame == 0 && clocks.renderFrame == 0, "frame clocks are readable before the first frame");

	LOG_INFO("--Profiling hooks: {0} passed, {1} failed--", passed, failed);
}
