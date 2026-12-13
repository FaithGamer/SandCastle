#pragma once

#include <SandCastle.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Job pool (Jobs) test suite. Runs headless: no Engine::Init, no window.
// The pool is started and stopped here with chosen sizes.

namespace JobsTests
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

	// Wait until flag is set, at most 5 seconds. False on timeout (the test fails instead of hanging).
	inline bool SpinUntil(const std::atomic<bool>& flag)
	{
		auto start = std::chrono::steady_clock::now();
		while (!flag.load())
		{
			if (std::chrono::steady_clock::now() - start > std::chrono::seconds(5))
				return false;
			std::this_thread::yield();
		}
		return true;
	}

	// Every index of [0, count) seen exactly once; also records the chunk bounds.
	inline bool CoversOnce(size_t count, size_t minChunk, std::vector<std::pair<size_t, size_t>>* chunks = nullptr)
	{
		using namespace SandCastle;
		std::vector<std::atomic<int>> hits(count);
		std::mutex chunkMutex;
		Jobs::ParallelFor("test.cover", count, minChunk, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; i++)
					hits[i].fetch_add(1);
				if (chunks)
				{
					std::lock_guard lock(chunkMutex);
					chunks->push_back({ begin, end });
				}
			}).Wait();
		for (auto& h : hits)
			if (h.load() != 1)
				return false;
		if (chunks)
			std::sort(chunks->begin(), chunks->end());
		return true;
	}
}

inline void JobsTest()
{
	using namespace SandCastle;
	using namespace JobsTests;

	Log::Instance()->Init();
	LOG_INFO("--Job pool test suite--");

	// The cap: cores - 2, at least 1, at most 16.
	Check(Jobs::DefaultThreadCount(0) == 1, "cap: unknown core count gives 1");
	Check(Jobs::DefaultThreadCount(2) == 1, "cap: 2 cores give 1");
	Check(Jobs::DefaultThreadCount(3) == 1, "cap: 3 cores give 1");
	Check(Jobs::DefaultThreadCount(8) == 6, "cap: Steam Deck's 8 give 6");
	Check(Jobs::DefaultThreadCount(18) == 16, "cap: 18 cores give 16");
	Check(Jobs::DefaultThreadCount(24) == 16, "cap: 24 cores give 16");
	Check(Jobs::DefaultThreadCount(64) == 16, "cap: 64 cores give 16");

	Jobs::Start(0);
	Check(Jobs::ThreadCount() == Jobs::DefaultThreadCount(std::thread::hardware_concurrency()),
		"Start(0) uses the default size");
	Jobs::Stop();
	Check(Jobs::ThreadCount() == 0, "Stop joins the threads");
	Jobs::Start(20);
	Check(Jobs::ThreadCount() == 20, "an explicit size may go above the cap");
	Jobs::Stop();

	Jobs::Start(4);

	// Run / Wait.
	{
		std::atomic<int> value = 0;
		JobHandle h = Jobs::Run("test.run", [&] { value = 42; });
		h.Wait();
		Check(value == 42, "Run then Wait: the job ran");
		Check(h.Done(), "Done after Wait");
		Check(JobHandle().Done(), "a default handle is done");
		JobHandle().Wait(); // must return at once

		std::atomic<bool> release = false;
		std::atomic<bool> started = false;
		JobHandle slow = Jobs::Run("test.slow", [&] { started = true; SpinUntil(release); });
		Check(SpinUntil(started), "a job starts on the pool");
		Check(!slow.Done(), "not Done while running");
		release = true;
		slow.Wait();
		Check(slow.Done(), "Done once waited");

		std::atomic<int> many = 0;
		std::vector<JobHandle> handles;
		for (int i = 0; i < 100; i++)
			handles.push_back(Jobs::Run("test.many", [&] { many.fetch_add(1); }));
		for (auto& handle : handles)
			handle.Wait();
		Check(many == 100, "100 jobs all ran");
	}

	// ParallelFor covers every index once, with the same chunks whatever the thread count.
	{
		Check(CoversOnce(1, 1), "ParallelFor: 1 index");
		Check(CoversOnce(63, 1), "ParallelFor: 63 indexes");
		Check(CoversOnce(10007, 1), "ParallelFor: 10007 indexes");
		Check(CoversOnce(10007, 500), "ParallelFor: 10007 indexes, minChunk 500");
		Check(CoversOnce(5, 100), "ParallelFor: minChunk larger than count");
		Check(Jobs::ParallelFor("test.empty", 0, 1, [](size_t, size_t) {}).Done(), "ParallelFor of 0 is done at once");

		std::vector<std::pair<size_t, size_t>> chunks4, chunks1, chunks16;
		CoversOnce(10007, 7, &chunks4);
		Jobs::Stop();
		Jobs::Start(1);
		CoversOnce(10007, 7, &chunks1);
		Jobs::Stop();
		Jobs::Start(16);
		CoversOnce(10007, 7, &chunks16);
		Jobs::Stop();
		Check(!chunks4.empty() && chunks4 == chunks1 && chunks4 == chunks16, "chunks don't depend on the thread count");
	}

	// Nested ParallelFor inside a job, with a pool of one thread: no deadlock.
	{
		Jobs::Start(1);
		std::atomic<size_t> sum = 0;
		std::atomic<bool> finished = false;
		JobHandle outer = Jobs::Run("test.outer", [&]
			{
				Jobs::ParallelFor("test.inner", 1000, 10, [&](size_t begin, size_t end)
					{
						for (size_t i = begin; i < end; i++)
							sum.fetch_add(i);
					}).Wait();
				finished = true;
			});
		Check(SpinUntil(finished), "nested ParallelFor with 1 thread finishes");
		outer.Wait();
		Check(sum == 999 * 1000 / 2, "nested ParallelFor covers every index");
		Jobs::Stop();
	}

	// WaitEcsReaders waits only readers; readers are live until waited, not until done.
	{
		Jobs::Start(2);
		Check(Jobs::LiveEcsReaders() == 0, "no live reader at start");

		std::atomic<bool> releasePlain = false;
		std::atomic<bool> plainStarted = false;
		JobHandle plain = Jobs::Run("test.plain", [&] { plainStarted = true; SpinUntil(releasePlain); });
		Check(SpinUntil(plainStarted), "the plain job runs");

		std::atomic<bool> readerRan = false;
		JobHandle reader = Jobs::Run("test.reader", [&] { readerRan = true; }, JobKind::EcsReader);
		Check(Jobs::LiveEcsReaders() == 1, "a reader is live from Run");
		JobInfo info;
		Check(Jobs::FirstLiveEcsReader(info) && std::string(info.name) == "test.reader", "the live reader is named");
#ifndef SANDCASTLE_DISTRIB
		Check(info.file != nullptr && info.line > 0, "the live reader knows where it was run");
#endif
		Check(SpinUntil(readerRan), "the reader runs");
		while (!reader.Done())
			std::this_thread::yield();
		Check(Jobs::LiveEcsReaders() == 1, "a finished reader stays live until waited");

		Jobs::WaitEcsReaders();
		Check(Jobs::LiveEcsReaders() == 0, "WaitEcsReaders ends every live reader");
		Check(!plain.Done(), "WaitEcsReaders leaves a plain job running");
		releasePlain = true;
		plain.Wait();

		JobHandle r2 = Jobs::ParallelFor("test.reader2", 100, 1, [](size_t, size_t) {}, JobKind::EcsReader);
		Check(Jobs::LiveEcsReaders() == 1, "a ParallelFor reader is live");
		r2.Wait();
		Check(Jobs::LiveEcsReaders() == 0, "a handle's Wait ends its reader");
		r2.Wait();
		Check(Jobs::LiveEcsReaders() == 0, "waiting twice is harmless");
		Jobs::Stop();
	}

#ifndef SANDCASTLE_DISTRIB
	// The wait ledger.
	{
		Jobs::Start(2);
		Jobs::SetWaitLedger(true);
		std::atomic<bool> release = false;
		JobHandle h = Jobs::Run("test.ledger", [&]
			{
				SpinUntil(release);
			});
		std::thread releaser([&] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); release = true; });
		h.Wait();
		releaser.join();
		Jobs::Run("test.ledger", [] {}).Wait();
		std::vector<JobWait> waits;
		Jobs::DrainWaits(waits);
		Check(waits.size() == 2, "the ledger has one row per call site x job");
		bool slowSeen = false;
		for (auto& w : waits)
			if (w.blocks == 1 && w.ms >= 4.0 && std::string(w.job) == "test.ledger")
				slowSeen = true;
		Check(slowSeen, "a slow wait counts its ms and a block");
		std::vector<JobWait> again;
		Jobs::DrainWaits(again);
		Check(again.empty(), "DrainWaits empties the ledger");
		Jobs::SetWaitLedger(false);
		Jobs::Run("test.ledger", [] {}).Wait();
		Jobs::DrainWaits(again);
		Check(again.empty(), "nothing recorded while off");

		// Rows are kept apart by the thread that waited.
		Jobs::SetWaitLedger(true);
		const JobThread before = Jobs::ThisThread();
		Jobs::TagThisThread(JobThread::Main);
		Check(Jobs::ThisThread() == JobThread::Main, "TagThisThread tags the calling thread");
		Jobs::Run("test.tagged", [] {}).Wait();
		JobThread waiter = JobThread::Other;
		std::thread other([&]
			{
				waiter = Jobs::ThisThread();
				Jobs::Run("test.tagged", [] {}).Wait();
			});
		other.join();
		Check(waiter == JobThread::Other, "an untagged thread is Other");
		Jobs::DrainWaits(again);
		bool mainRow = false, otherRow = false;
		for (auto& w : again)
		{
			mainRow |= w.thread == JobThread::Main;
			otherRow |= w.thread == JobThread::Other;
		}
		Check(again.size() == 2 && mainRow && otherRow, "a wait row names the thread that waited");
		Jobs::SetWaitLedger(false);
		Jobs::TagThisThread(before);
		Jobs::Stop();
	}

	// The run times.
	{
		Jobs::Start(2);
		std::vector<JobRun> runs;
		Jobs::Run("test.untimed", [] {}).Wait();
		Jobs::DrainRuns(runs);
		Check(runs.empty(), "no run times while off");

		Jobs::SetRunTimes(true);
		Jobs::Run("test.run", [] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); }).Wait();
		Jobs::ParallelFor("test.runfor", 1000, 1, [](size_t, size_t) {}).Wait();
		const JobPoolUse use = Jobs::DrainRuns(runs);
		const JobRun* run = nullptr;
		const JobRun* runFor = nullptr;
		for (auto& r : runs)
		{
			if (std::string(r.job) == "test.run") run = &r;
			if (std::string(r.job) == "test.runfor") runFor = &r;
		}
		Check(run && run->ms >= 4.0 && run->chunks == 1, "a Run's run time is timed");
		Check(runFor && runFor->chunks == 63, "a ParallelFor counts its chunks, wherever they ran");
		Check(use.threads == 2 && use.wallMs > 0.0 && use.busyShare >= 0.f && use.busyShare <= 1.f,
			"the pool's busy share is a share");
		std::vector<JobRun> again;
		Jobs::DrainRuns(again);
		Check(again.empty(), "DrainRuns gives only what ran since the last drain");
		Jobs::SetRunTimes(false);
		Jobs::Run("test.run", [] {}).Wait();
		Jobs::DrainRuns(again);
		Check(again.empty(), "nothing timed once off");
		Jobs::Stop();
	}
#endif

	LOG_INFO("--Job pool: {0} passed, {1} failed--", passed, failed);
}
