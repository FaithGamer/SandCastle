#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <source_location>
#include <vector>

namespace SandCastle
{
	namespace JobsInternal { struct JobState; }

	/// @brief What a job touches. EcsReader: it reads the registry (and only reads it); it counts as live
	/// from Jobs::Run until it is waited (its handle's Wait or Jobs::WaitEcsReaders), not until it finishes.
	enum class JobKind { Plain, EcsReader };

	/// @brief A job to wait on. Cheap to copy; default-constructed = already done.
	class JobHandle
	{
	public:
		JobHandle() = default;
		/// @brief Block until the job is done. Helps: runs the job's own work still queued on this thread
		/// (so a job can wait on its own ParallelFor, even with a pool of one thread).
		void Wait(std::source_location at = std::source_location::current());
		/// @brief True once the job has finished (a default handle is always done).
		bool Done() const;
	private:
		friend class Jobs;
		explicit JobHandle(std::shared_ptr<JobsInternal::JobState> state) : m_state(std::move(state)) {}
		std::shared_ptr<JobsInternal::JobState> m_state;
	};

	/// @brief Which kind of thread: the engine tags its main thread (Engine::Init), its render thread
	/// (Renderer2D's init) and the pool's threads; any other thread is Other unless tagged (Jobs::TagThisThread).
	enum class JobThread : uint8_t { Other, Main, Render, Pool };

	/// @brief The tag's name: "other", "main", "render", "pool".
	const char* ToString(JobThread thread);

	/// @brief One row of the wait ledger: a call site waiting on a job, on one kind of thread (dev builds only).
	/// ms: total time the caller spent in the wait; blocks: waits that took over 2 microseconds;
	/// thread: the thread that waited (rows are kept apart by it).
	struct JobWait
	{
		const char* file;
		const char* function;
		uint32_t line;
		const char* job;
		double ms;
		uint32_t blocks;
		JobThread thread = JobThread::Other;
	};

	/// @brief One row of the run times (dev builds only): a job's run time, by job name.
	/// ms: time spent running its work (its Run, or its ParallelFor's chunks), summed over every thread that ran
	/// it; waiterMs: the part of ms run by threads waiting on it (main, render: a wait helps), the rest ran on
	/// the pool; chunks: chunks run (a Run is one).
	struct JobRun
	{
		const char* job;
		double ms;
		double waiterMs;
		uint32_t chunks;
	};

	/// @brief How busy the pool was between two DrainRuns (dev builds only).
	/// wallMs: time since the previous drain; busyMs: time the pool's threads spent running jobs, summed over
	/// them; threads: the pool's size; busyShare: busyMs / (wallMs x threads), 0 to 1.
	struct JobPoolUse
	{
		double wallMs = 0.0;
		double busyMs = 0.0;
		int threads = 0;
		float busyShare = 0.f;
	};

	/// @brief Where a job was run, for error messages. file/function are null in Distrib.
	struct JobInfo
	{
		const char* name = nullptr;
		const char* file = nullptr;
		const char* function = nullptr;
		uint32_t line = 0;
	};

	/// @brief The engine's shared job pool: min(cores - 2, 16) threads, at least 1 (EngineSettings job_threads
	/// overrides it). Started by Engine::Init, stopped at shutdown. Job names are string literals.
	class Jobs
	{
	public:
		/// @brief Queue fn on the pool. An EcsReader job only reads the registry (rule D).
		static JobHandle Run(const char* name, std::function<void()> fn, JobKind kind = JobKind::Plain,
			std::source_location at = std::source_location::current());
		/// @brief Run fn(begin, end) over [0, count) in chunks of at least minChunk, on the pool. One job:
		/// one handle, one name. Chunk bounds depend only on count and minChunk, never on the thread count.
		static JobHandle ParallelFor(const char* name, size_t count, size_t minChunk,
			std::function<void(size_t begin, size_t end)> fn, JobKind kind = JobKind::Plain,
			std::source_location at = std::source_location::current());
		/// @brief Wait every EcsReader job run and not yet waited (Plain jobs are left running).
		/// Call before structural ECS changes (create, destroy, add, remove).
		static void WaitEcsReaders(std::source_location at = std::source_location::current());
		/// @brief Number of pool threads (0 before the pool starts).
		static int ThreadCount();

		/// @brief The automatic pool size for this many hardware threads: hardwareThreads - 2 (main and render),
		/// at least 1, at most 16.
		static int DefaultThreadCount(unsigned hardwareThreads);
		/// @brief Start the pool with this many threads (0 = DefaultThreadCount). Engine::Init calls it; a Run
		/// before it starts the pool with the default. Does nothing if already started.
		static void Start(int threads = 0);
		/// @brief Run every queued job, then join the threads. Engine::Launch calls it at shutdown.
		static void Stop();

		/// @brief EcsReader jobs run and not yet waited.
		static int LiveEcsReaders();
		/// @brief The oldest live EcsReader job, if any (for error messages).
		static bool FirstLiveEcsReader(JobInfo& out);

		/// @brief Tag the calling thread (a thread-local), for the wait ledger's and the run times' rows. The
		/// engine tags its main, render and pool threads; a game may tag a thread of its own.
		static void TagThisThread(JobThread thread);
		/// @brief The calling thread's tag (Other if untagged).
		static JobThread ThisThread();

#ifndef SANDCASTLE_DISTRIB
		/// @brief The wait ledger (dev builds only): while on, every Wait and WaitEcsReaders is timed per call
		/// site x job. On or off, emptied either way. Off by default.
		static void SetWaitLedger(bool on);
		/// @brief True while the wait ledger records.
		static bool IsWaitLedgerOn();
		/// @brief Add the ledger's rows into `into` (matched by call site and job), then empty the ledger.
		static void DrainWaits(std::vector<JobWait>& into);
		/// @brief The run times (dev builds only): while on, every job's work is timed (two clock reads per
		/// chunk, no lock, no allocation) into a per-thread table. Off by default. Turning it on or off starts
		/// DrainRuns' and the ImGui window's next interval from now.
		static void SetRunTimes(bool on);
		/// @brief True while the run times record.
		static bool IsRunTimesOn();
		/// @brief Add the run times since the previous DrainRuns into `into` (matched by job name), and return
		/// how busy the pool was over that time. Call it once a frame for ms a frame (from any one thread).
		static JobPoolUse DrainRuns(std::vector<JobRun>& into);
		/// @brief ImGui "Jobs" window: pool size, live readers, the ledger's waits slowest first (with the
		/// thread that waited), and the run times with the pool's busy share. Call from a System's OnImGui. Its
		/// totals are kept apart from DrainWaits and DrainRuns. Draws nothing in an engine build without ImGui
		/// (SC_IMGUI).
		static void ShowImGui(bool* open = nullptr);
#endif
	};
}
