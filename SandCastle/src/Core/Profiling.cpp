#include "pch.h"
#include "SandCastle/Core/Profiling.h"
#include "SandCastle/Core/Log.h"

#include <atomic>

namespace SandCastle
{

	std::unordered_map<String, Profiling::ProfilingClock> Profiling::clocks;

	void SandCastle::Profiling::StartClock(String name)

	{
		auto clock_it = clocks.find(name);
		if (clock_it == clocks.end())
		{
			auto it = clocks.insert(std::make_pair(name, ProfilingClock()));
			it.first->second.clock.Restart();
		}
		else
		{
			clock_it->second.clock.Restart();
		}
	}

	void SandCastle::Profiling::StopClock(String name) 
	{
		auto clock_it = clocks.find(name);
		if (clock_it == clocks.end())
		{
			LOG_WARN("StopClock: No profiling clock with the name {0}", name);
			return;
		}
		clock_it->second.lastCycle = clock_it->second.clock.GetElapsed();
	}

	void Profiling::LogAllClocks()
	{
		for (auto& clock_kvp : clocks)
		{
			auto& clock = clock_kvp.second;
			String name = clock_kvp.first;
			float ms = clock.lastCycle * 1000.f;
			LOG_INFO("{0}: {1}ms", name, ms);
		}
	}

	float Profiling::GetLastCycleMs(String name)
	{
		auto clock_it = clocks.find(name);
		if (clock_it == clocks.end())
		{
			LOG_WARN("GetLastCycle: No profiling clock with the name {0}", name);
			return 0.f;
		}
		return clock_it->second.lastCycle * 1000.f;
	}


	namespace
	{
		// One writer each (main or render thread), any reader: relaxed atomics, no lock.
		struct AtomicFrameClocks
		{
			std::atomic<float> frameMs{ 0.f };
			std::atomic<float> cpuMainMs{ 0.f };
			std::atomic<float> renderWaitMs{ 0.f };
			std::atomic<float> renderWorkMs{ 0.f };
			std::atomic<float> readbackPollMs{ 0.f };
			std::atomic<float> swapMs{ 0.f };
			std::atomic<uint64_t> mainFrame{ 0 };
			std::atomic<uint64_t> renderFrame{ 0 };
		};
		AtomicFrameClocks g_frame;
	}

	Profiling::FrameClocks Profiling::GetFrameClocks()
	{
		FrameClocks c;
		c.frameMs = g_frame.frameMs.load(std::memory_order_relaxed);
		c.cpuMainMs = g_frame.cpuMainMs.load(std::memory_order_relaxed);
		c.renderWaitMs = g_frame.renderWaitMs.load(std::memory_order_relaxed);
		c.renderWorkMs = g_frame.renderWorkMs.load(std::memory_order_relaxed);
		c.readbackPollMs = g_frame.readbackPollMs.load(std::memory_order_relaxed);
		c.swapMs = g_frame.swapMs.load(std::memory_order_relaxed);
		c.cpuRenderMs = c.renderWorkMs + c.readbackPollMs + c.swapMs;
		c.mainFrame = g_frame.mainFrame.load(std::memory_order_relaxed);
		c.renderFrame = g_frame.renderFrame.load(std::memory_order_relaxed);
		return c;
	}

	void Profiling::RecordRenderWait(float renderWaitMs)
	{
		g_frame.renderWaitMs.store(renderWaitMs, std::memory_order_relaxed);
	}

	void Profiling::RecordMainFrame(float frameMs, float cpuMainMs)
	{
		g_frame.frameMs.store(frameMs, std::memory_order_relaxed);
		g_frame.cpuMainMs.store(cpuMainMs, std::memory_order_relaxed);
		g_frame.mainFrame.fetch_add(1, std::memory_order_relaxed);
	}

	void Profiling::RecordRenderFrame(float workMs, float readbackPollMs, float swapMs)
	{
		g_frame.renderWorkMs.store(workMs, std::memory_order_relaxed);
		g_frame.readbackPollMs.store(readbackPollMs, std::memory_order_relaxed);
		g_frame.swapMs.store(swapMs, std::memory_order_relaxed);
		g_frame.renderFrame.fetch_add(1, std::memory_order_relaxed);
	}
}
