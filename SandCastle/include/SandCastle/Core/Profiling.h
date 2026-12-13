#pragma once

#include <cstdint>
#include <vector>
#include "SandCastle/Core/Time.h"
#include "SandCastle/Core/std_macros.h"

namespace SandCastle
{
	/// @brief Lightweight named-clock profiler.
	/// Pair StartClock / StopClock around a region; LogAllClocks logs the last cycle
	/// duration of every named clock. Use the START_PROFILING/STOP_PROFILING macros
	/// if you want the calls compiled out unless SC_PROFILING is defined.
	class Profiling
	{
	public:

		/// @brief Start (or restart) the named clock.
		static void StartClock(String name);
		/// @brief Stop the named clock and store its elapsed time as last cycle.
		static void StopClock(String name);
		/// @brief Log the last-cycle duration of every clock to the engine logger.
		static void LogAllClocks();
		/// @brief Return the last-cycle duration of the named clock, in milliseconds.
		static float GetLastCycleMs(String name);

		/// @brief The engine's frame clocks, in milliseconds (dev builds with SC_PROFILING: the engine's Debug and
		/// Release; all zero in Distrib). Each value is the last finished one: the render values are of the
		/// frame the render thread last finished, usually the one before the main values' frame.
		struct FrameClocks
		{
			/// @brief Main thread, start of Systems::Update to after Renderer2D::Process ("frame_time").
			float frameMs = 0.f;
			/// @brief Main thread, start of Systems::Update to before Renderer2D::Process ("cpu_main").
			float cpuMainMs = 0.f;
			/// @brief Main thread, inside Renderer2D::Process waiting for the render thread to finish the
			/// previous frame (with a GPU or vsync bound frame, it grows here).
			float renderWaitMs = 0.f;
			/// @brief Render thread, its whole frame ("cpu_render") = renderWorkMs + readbackPollMs + swapMs.
			float cpuRenderMs = 0.f;
			/// @brief Render thread, its own work: compute pass, batching, drawing, layers, post, ImGui.
			float renderWorkMs = 0.f;
			/// @brief Render thread, ComputeRuntime::PollReadbacks (the compute readbacks' fences and copies).
			float readbackPollMs = 0.f;
			/// @brief Render thread, the buffer swap (SDL_GL_SwapWindow): where vsync and a GPU running behind block.
			float swapMs = 0.f;
			/// @brief Frames the main thread has finished (frameMs's frame).
			uint64_t mainFrame = 0;
			/// @brief Frames the render thread has finished (cpuRenderMs's frame).
			uint64_t renderFrame = 0;
		};
		/// @brief The frame clocks, safe from any thread (main, render, a job), from the first frame on: each
		/// value is an atomic, written once a frame. Values of one thread may be read mid-update (one field
		/// from the frame before): fine for a profiler view, averaged over frames.
		static FrameClocks GetFrameClocks();

	public:
		struct ProfilingClock
		{
			Clock clock;
			Time lastCycle;
		};

		/// @brief Every named clock. Main thread only: StartClock inserts into it. The engine's own clocks
		/// ("frame_time", "cpu_main", "cpu_render") are written there by the main thread; read them from
		/// any other thread with GetFrameClocks.
		static std::unordered_map<String, ProfilingClock> clocks;
	private:
		friend class Systems;
		friend class Renderer2D;
		static void RecordMainFrame(float frameMs, float cpuMainMs);
		static void RecordRenderWait(float renderWaitMs);
		static void RecordRenderFrame(float workMs, float readbackPollMs, float swapMs);

	};
}

#ifdef SC_PROFILING
/// @brief Begin a named profiler scope. Compiled out unless SC_PROFILING is defined.
#define START_PROFILING(clockName) Profiling::StartClock(clockName)
/// @brief End a named profiler scope. Compiled out unless SC_PROFILING is defined.
#define STOP_PROFILING(clockName) Profiling::StopClock(clockName)
#else
#define START_PROFILING(clockName)
#define STOP_PROFILING(clockName)
#endif
