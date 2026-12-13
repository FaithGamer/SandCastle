#include "pch.h"
#include "SandCastle/Core/Jobs.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

#ifdef SC_IMGUI
#include <imgui/imgui.h>
#endif

namespace SandCastle
{
	namespace JobsInternal
	{
		// One Run or one ParallelFor. A Run is one chunk calling `single`; a ParallelFor is `chunks` chunks
		// calling `ranged`. Any thread may claim a chunk: pool threads through queued tickets, a waiter directly.
		struct JobState
		{
			const char* name = "";
			JobKind kind = JobKind::Plain;
#ifndef SANDCASTLE_DISTRIB
			const char* file = nullptr;
			const char* function = nullptr;
			uint32_t line = 0;
#endif
			std::function<void()> single;
			std::function<void(size_t, size_t)> ranged;
			size_t count = 0;
			size_t chunk = 1;
			size_t chunks = 1;
			std::atomic<size_t> next{ 0 };
			std::atomic<size_t> remaining{ 1 };
			std::atomic<bool> done{ false };
			std::atomic<bool> readerLive{ false };
		};
	}

	namespace
	{
		using JobsInternal::JobState;

		constexpr int kMaxAutoThreads = 16;
		// ParallelFor aims for this many chunks (fewer if minChunk is larger). A constant, so the chunk bounds
		// never depend on the thread count.
		constexpr size_t kTargetChunks = 64;

		struct Pool
		{
			std::mutex mutex;                    // guards queue, stopping; doneCv waits on it
			std::condition_variable workCv;      // pool threads: a ticket is queued, or stop
			std::condition_variable doneCv;      // waiters: a job finished
			std::deque<std::shared_ptr<JobState>> queue; // tickets: each claims chunks of its job until none left
			bool stopping = false;

			std::mutex startMutex;               // Start/Stop
			std::vector<std::thread> threads;
			std::atomic<int> threadCount{ 0 };

			std::mutex readersMutex;             // live EcsReader jobs, oldest first
			std::vector<std::shared_ptr<JobState>> readers;
			std::atomic<int> liveReaders{ 0 };

			~Pool() { StopThreads(); }
			void StartThreads(int threads);
			void StopThreads();
			void ThreadMain();
		};

		Pool& ThePool()
		{
			static Pool pool;
			return pool;
		}

		void Finish(JobState& s)
		{
			Pool& p = ThePool();
			{
				// Set under the lock: a waiter checks `done` under it before sleeping, so no wake is lost.
				std::lock_guard lock(p.mutex);
				s.done.store(true, std::memory_order_release);
			}
			p.doneCv.notify_all();
		}

		thread_local JobThread t_thread = JobThread::Other;

#ifndef SANDCASTLE_DISTRIB
		// ── The run times ──
		// Each thread that runs job work gets one table, made on its first timed chunk (one allocation per
		// thread, never per job) and kept for the program's life. Only its thread writes it, with plain
		// relaxed stores of ever-growing totals; a reader keeps the totals it saw last and takes the difference.
		// No lock, no read-modify-write on the hot path.
		constexpr size_t kRunSlots = 64; // job names a thread can tell apart; more share the "(other jobs)" slot
		const char* const kOtherJobs = "(other jobs)";

		struct RunSlot
		{
			std::atomic<const char*> name{ nullptr };
			std::atomic<uint64_t> ns{ 0 };
			std::atomic<uint32_t> chunks{ 0 };
		};

		struct RunTable
		{
			std::atomic<JobThread> thread{ JobThread::Other };
			RunSlot slots[kRunSlots];
			RunSlot other; // name kOtherJobs
		};

		std::atomic<bool> g_runsOn{ false };
		std::mutex g_runsMutex; // the table list (a thread's first chunk), and the readers' cursors
		std::vector<std::unique_ptr<RunTable>> g_runTables;
		thread_local RunTable* t_runTable = nullptr;

		RunTable& ThisRunTable()
		{
			if (!t_runTable)
			{
				auto table = std::make_unique<RunTable>();
				table->other.name.store(kOtherJobs, std::memory_order_relaxed);
				table->thread.store(t_thread, std::memory_order_relaxed);
				std::lock_guard lock(g_runsMutex);
				t_runTable = g_runTables.emplace_back(std::move(table)).get();
			}
			return *t_runTable;
		}

		void RecordRun(const char* name, uint64_t ns)
		{
			RunTable& t = ThisRunTable();
			// Names are string literals: the pointer is the key (one name may get two slots across TUs; the
			// readers merge them by text).
			size_t i = (reinterpret_cast<uintptr_t>(name) >> 3) & (kRunSlots - 1);
			RunSlot* slot = &t.other;
			for (size_t probe = 0; probe < kRunSlots; probe++, i = (i + 1) & (kRunSlots - 1))
			{
				const char* at = t.slots[i].name.load(std::memory_order_relaxed);
				if (at == name)
				{
					slot = &t.slots[i];
					break;
				}
				if (!at)
				{
					t.slots[i].name.store(name, std::memory_order_release);
					slot = &t.slots[i];
					break;
				}
			}
			slot->ns.store(slot->ns.load(std::memory_order_relaxed) + ns, std::memory_order_relaxed);
			slot->chunks.store(slot->chunks.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
		}

		// A reader's view: the totals it saw last, per table and slot (slot kRunSlots is "other").
		struct RunCursor
		{
			struct Seen { uint64_t ns = 0; uint32_t chunks = 0; };
			std::vector<std::vector<Seen>> seen;
			std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
		};
		RunCursor g_drainCursor;

		void AddRun(std::vector<JobRun>& into, const char* name, double ms, double waiterMs, uint32_t chunks)
		{
			for (JobRun& r : into)
				if (r.job == name || std::strcmp(r.job, name) == 0)
				{
					r.ms += ms;
					r.waiterMs += waiterMs;
					r.chunks += chunks;
					return;
				}
			into.push_back(JobRun{ name, ms, waiterMs, chunks });
		}

		// Under g_runsMutex. Adds what ran since the cursor's last read (into may be null: only move the cursor).
		JobPoolUse ReadRuns(RunCursor& c, std::vector<JobRun>* into)
		{
			const auto now = std::chrono::steady_clock::now();
			JobPoolUse use;
			use.wallMs = std::chrono::duration<double, std::milli>(now - c.last).count();
			c.last = now;
			c.seen.resize(g_runTables.size());
			for (size_t t = 0; t < g_runTables.size(); t++)
			{
				RunTable& table = *g_runTables[t];
				const bool pool = table.thread.load(std::memory_order_relaxed) == JobThread::Pool;
				auto& seen = c.seen[t];
				seen.resize(kRunSlots + 1);
				for (size_t i = 0; i <= kRunSlots; i++)
				{
					RunSlot& slot = i < kRunSlots ? table.slots[i] : table.other;
					const char* name = slot.name.load(std::memory_order_acquire);
					if (!name)
						continue;
					const uint64_t ns = slot.ns.load(std::memory_order_relaxed);
					const uint32_t chunks = slot.chunks.load(std::memory_order_relaxed);
					const double ms = (double)(ns - seen[i].ns) / 1e6;
					const uint32_t dChunks = chunks - seen[i].chunks;
					seen[i] = { ns, chunks };
					if (dChunks == 0)
						continue;
					if (pool)
						use.busyMs += ms;
					if (into)
						AddRun(*into, name, ms, pool ? 0.0 : ms, dChunks);
				}
			}
			use.threads = ThePool().threadCount.load(std::memory_order_acquire);
			if (use.threads > 0 && use.wallMs > 0.0)
				use.busyShare = (float)std::min(1.0, use.busyMs / (use.wallMs * use.threads));
			return use;
		}
#endif

		void RunChunkWork(JobState& s, size_t i)
		{
			if (s.ranged)
			{
				const size_t begin = i * s.chunk;
				const size_t end = std::min(s.count, begin + s.chunk);
				s.ranged(begin, end);
			}
			else
			{
				s.single();
			}
		}

		// Claim and run one chunk of s. False when every chunk is already claimed.
		bool RunOneChunk(JobState& s)
		{
			const size_t i = s.next.fetch_add(1, std::memory_order_relaxed);
			if (i >= s.chunks)
				return false;
#ifndef SANDCASTLE_DISTRIB
			if (g_runsOn.load(std::memory_order_relaxed))
			{
				const auto start = std::chrono::steady_clock::now();
				RunChunkWork(s, i);
				const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
				RecordRun(s.name, (uint64_t)ns);
			}
			else
#endif
			{
				RunChunkWork(s, i);
			}
			if (s.remaining.fetch_sub(1, std::memory_order_acq_rel) == 1)
				Finish(s);
			return true;
		}

		void Pool::ThreadMain()
		{
			t_thread = JobThread::Pool;
			for (;;)
			{
				std::shared_ptr<JobState> s;
				{
					std::unique_lock lock(mutex);
					workCv.wait(lock, [this] { return stopping || !queue.empty(); });
					if (queue.empty())
						return; // stopping, and every queued job has run
					s = std::move(queue.front());
					queue.pop_front();
				}
				while (RunOneChunk(*s)) {}
			}
		}

		void Pool::StartThreads(int count)
		{
			std::lock_guard startLock(startMutex);
			if (!threads.empty())
				return;
			if (count <= 0)
				count = Jobs::DefaultThreadCount(std::thread::hardware_concurrency());
			{
				std::lock_guard lock(mutex);
				stopping = false;
			}
			threads.reserve(count);
			for (int i = 0; i < count; i++)
				threads.emplace_back([this] { ThreadMain(); });
			threadCount.store(count, std::memory_order_release);
		}

		void Pool::StopThreads()
		{
			std::lock_guard startLock(startMutex);
			if (threads.empty())
				return;
			{
				std::lock_guard lock(mutex);
				stopping = true;
			}
			workCv.notify_all();
			for (auto& t : threads)
				t.join();
			threads.clear();
			threadCount.store(0, std::memory_order_release);
		}

		// Block until s is done, running its unclaimed chunks on this thread meanwhile. Only s's own work:
		// a wait on the main thread never picks up an unrelated long job.
		void WaitState(JobState& s)
		{
			while (!s.done.load(std::memory_order_acquire))
			{
				if (RunOneChunk(s))
					continue;
				Pool& p = ThePool();
				std::unique_lock lock(p.mutex);
				p.doneCv.wait(lock, [&s] { return s.done.load(std::memory_order_acquire); });
			}
		}

		// An EcsReader stops being live the first time it is waited.
		void MarkWaited(const std::shared_ptr<JobState>& s)
		{
			if (s->kind != JobKind::EcsReader || !s->readerLive.exchange(false, std::memory_order_acq_rel))
				return;
			Pool& p = ThePool();
			std::lock_guard lock(p.readersMutex);
			auto it = std::find(p.readers.begin(), p.readers.end(), s);
			if (it != p.readers.end())
				p.readers.erase(it);
			p.liveReaders.fetch_sub(1, std::memory_order_acq_rel);
		}

		void Queue(const std::shared_ptr<JobState>& s, size_t tickets, const std::source_location& at)
		{
#ifndef SANDCASTLE_DISTRIB
			s->file = at.file_name();
			s->function = at.function_name();
			s->line = at.line();
#else
			(void)at;
#endif
			Pool& p = ThePool();
			if (p.threadCount.load(std::memory_order_acquire) == 0)
				p.StartThreads(0);
			if (s->kind == JobKind::EcsReader)
			{
				s->readerLive.store(true, std::memory_order_release);
				std::lock_guard lock(p.readersMutex);
				p.readers.push_back(s);
				p.liveReaders.fetch_add(1, std::memory_order_acq_rel);
			}
			{
				std::lock_guard lock(p.mutex);
				for (size_t i = 0; i < tickets; i++)
					p.queue.push_back(s);
			}
			if (tickets == 1)
				p.workCv.notify_one();
			else
				p.workCv.notify_all();
		}

#ifndef SANDCASTLE_DISTRIB
		// ── The wait ledger ──
		constexpr double kBlockMs = 0.002; // a wait over 2 microseconds is a block

		struct PanelRow
		{
			JobWait wait;
			uint32_t count = 0;
			double maxMs = 0.0;
		};

		std::atomic<bool> g_ledgerOn{ false };
		std::mutex g_ledgerMutex;
		std::vector<JobWait> g_drainRows;  // for DrainWaits
		std::vector<PanelRow> g_panelRows; // for the ImGui panel, kept apart

		bool SameStr(const char* a, const char* b)
		{
			return a == b || (a && b && std::strcmp(a, b) == 0);
		}

		bool SameRow(const JobWait& w, const char* file, uint32_t line, const char* job, JobThread thread)
		{
			return w.line == line && w.thread == thread && SameStr(w.file, file) && SameStr(w.job, job);
		}

		void Record(const std::source_location& at, const char* job, double ms)
		{
			const uint32_t block = ms > kBlockMs ? 1u : 0u;
			const JobThread thread = t_thread;
			std::lock_guard lock(g_ledgerMutex);
			if (!g_ledgerOn.load(std::memory_order_relaxed))
				return;

			JobWait* row = nullptr;
			for (JobWait& w : g_drainRows)
				if (SameRow(w, at.file_name(), at.line(), job, thread)) { row = &w; break; }
			if (!row)
				row = &g_drainRows.emplace_back(JobWait{ at.file_name(), at.function_name(), at.line(), job, 0.0, 0, thread });
			row->ms += ms;
			row->blocks += block;

			PanelRow* panel = nullptr;
			for (PanelRow& r : g_panelRows)
				if (SameRow(r.wait, at.file_name(), at.line(), job, thread)) { panel = &r; break; }
			if (!panel)
			{
				panel = &g_panelRows.emplace_back();
				panel->wait = JobWait{ at.file_name(), at.function_name(), at.line(), job, 0.0, 0, thread };
			}
			panel->wait.ms += ms;
			panel->wait.blocks += block;
			panel->count++;
			panel->maxMs = std::max(panel->maxMs, ms);
		}
#endif

		// Wait s, timed into the ledger when it is on, then mark it waited.
		void WaitAndMark(const std::shared_ptr<JobState>& s, const std::source_location& at)
		{
#ifndef SANDCASTLE_DISTRIB
			if (g_ledgerOn.load(std::memory_order_relaxed))
			{
				const auto start = std::chrono::steady_clock::now();
				WaitState(*s);
				const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
				Record(at, s->name, ms);
				MarkWaited(s);
				return;
			}
#else
			(void)at;
#endif
			WaitState(*s);
			MarkWaited(s);
		}
	}

	// ── JobHandle ──

	void JobHandle::Wait(std::source_location at)
	{
		if (m_state)
			WaitAndMark(m_state, at);
	}

	bool JobHandle::Done() const
	{
		return !m_state || m_state->done.load(std::memory_order_acquire);
	}

	// ── Jobs ──

	JobHandle Jobs::Run(const char* name, std::function<void()> fn, JobKind kind, std::source_location at)
	{
		auto s = std::make_shared<JobState>();
		s->name = name;
		s->kind = kind;
		s->single = std::move(fn);
		Queue(s, 1, at);
		return JobHandle(std::move(s));
	}

	JobHandle Jobs::ParallelFor(const char* name, size_t count, size_t minChunk,
		std::function<void(size_t begin, size_t end)> fn, JobKind kind, std::source_location at)
	{
		if (count == 0)
			return JobHandle();
		auto s = std::make_shared<JobState>();
		s->name = name;
		s->kind = kind;
		s->ranged = std::move(fn);
		s->count = count;
		s->chunk = std::max<size_t>(std::max<size_t>(minChunk, 1), (count + kTargetChunks - 1) / kTargetChunks);
		s->chunks = (count + s->chunk - 1) / s->chunk;
		s->remaining.store(s->chunks, std::memory_order_relaxed);
		if (ThePool().threadCount.load(std::memory_order_acquire) == 0)
			ThePool().StartThreads(0);
		const size_t tickets = std::min<size_t>(s->chunks, (size_t)ThreadCount());
		Queue(s, std::max<size_t>(tickets, 1), at);
		return JobHandle(std::move(s));
	}

	void Jobs::WaitEcsReaders(std::source_location at)
	{
		Pool& p = ThePool();
		std::vector<std::shared_ptr<JobState>> live;
		for (;;)
		{
			{
				std::lock_guard lock(p.readersMutex);
				if (p.readers.empty())
					return;
				live = p.readers;
			}
			for (auto& s : live)
				WaitAndMark(s, at);
		}
	}

	int Jobs::ThreadCount()
	{
		return ThePool().threadCount.load(std::memory_order_acquire);
	}

	int Jobs::DefaultThreadCount(unsigned hardwareThreads)
	{
		const int n = (int)hardwareThreads - 2;
		return std::clamp(n, 1, kMaxAutoThreads);
	}

	void Jobs::Start(int threads)
	{
		ThePool().StartThreads(threads);
	}

	void Jobs::Stop()
	{
		ThePool().StopThreads();
	}

	int Jobs::LiveEcsReaders()
	{
		return ThePool().liveReaders.load(std::memory_order_acquire);
	}

	bool Jobs::FirstLiveEcsReader(JobInfo& out)
	{
		Pool& p = ThePool();
		std::lock_guard lock(p.readersMutex);
		if (p.readers.empty())
			return false;
		const JobState& s = *p.readers.front();
		out = JobInfo{};
		out.name = s.name;
#ifndef SANDCASTLE_DISTRIB
		out.file = s.file;
		out.function = s.function;
		out.line = s.line;
#endif
		return true;
	}

	const char* ToString(JobThread thread)
	{
		switch (thread)
		{
		case JobThread::Main: return "main";
		case JobThread::Render: return "render";
		case JobThread::Pool: return "pool";
		default: return "other";
		}
	}

	void Jobs::TagThisThread(JobThread thread)
	{
		t_thread = thread;
#ifndef SANDCASTLE_DISTRIB
		if (t_runTable)
			t_runTable->thread.store(thread, std::memory_order_relaxed);
#endif
	}

	JobThread Jobs::ThisThread()
	{
		return t_thread;
	}

#ifndef SANDCASTLE_DISTRIB
	namespace
	{
		RunCursor g_panelCursor;
		std::vector<JobRun> g_panelRuns; // totals since the window's reset
		JobPoolUse g_panelUse;           // summed since the window's reset (busyShare recomputed)
	}

	void Jobs::SetRunTimes(bool on)
	{
		std::lock_guard lock(g_runsMutex);
		g_runsOn.store(on, std::memory_order_relaxed);
		// Both readers start their next interval now.
		ReadRuns(g_drainCursor, nullptr);
		ReadRuns(g_panelCursor, nullptr);
		g_panelRuns.clear();
		g_panelUse = {};
	}

	bool Jobs::IsRunTimesOn()
	{
		return g_runsOn.load(std::memory_order_relaxed);
	}

	JobPoolUse Jobs::DrainRuns(std::vector<JobRun>& into)
	{
		std::lock_guard lock(g_runsMutex);
		return ReadRuns(g_drainCursor, &into);
	}

	void Jobs::SetWaitLedger(bool on)
	{
		std::lock_guard lock(g_ledgerMutex);
		g_ledgerOn.store(on, std::memory_order_relaxed);
		g_drainRows.clear();
		g_panelRows.clear();
	}

	bool Jobs::IsWaitLedgerOn()
	{
		return g_ledgerOn.load(std::memory_order_relaxed);
	}

	void Jobs::DrainWaits(std::vector<JobWait>& into)
	{
		std::lock_guard lock(g_ledgerMutex);
		for (const JobWait& w : g_drainRows)
		{
			JobWait* dst = nullptr;
			for (JobWait& d : into)
				if (SameRow(d, w.file, w.line, w.job, w.thread)) { dst = &d; break; }
			if (dst)
			{
				dst->ms += w.ms;
				dst->blocks += w.blocks;
			}
			else
			{
				into.push_back(w);
			}
		}
		g_drainRows.clear();
	}

	void Jobs::ShowImGui(bool* open)
	{
#ifndef SC_IMGUI
		(void)open;
#else
		if (!ImGui::Begin("Jobs", open))
		{
			ImGui::End();
			return;
		}
		ImGui::Text("Pool: %d threads   Live readers: %d", ThreadCount(), LiveEcsReaders());
		bool on = IsWaitLedgerOn();
		if (ImGui::Checkbox("Record waits", &on))
			SetWaitLedger(on);
		ImGui::SameLine();
		if (ImGui::Button("Reset"))
		{
			std::lock_guard lock(g_ledgerMutex);
			g_panelRows.clear();
		}

		// The run times: totals since the window's reset, and the pool's busy share over that time.
		bool runsOn = IsRunTimesOn();
		if (ImGui::Checkbox("Record run times", &runsOn))
			SetRunTimes(runsOn);
		std::vector<JobRun> runs;
		JobPoolUse use;
		{
			std::lock_guard lock(g_runsMutex);
			const JobPoolUse step = ReadRuns(g_panelCursor, &g_panelRuns);
			if (runsOn)
			{
				g_panelUse.wallMs += step.wallMs;
				g_panelUse.busyMs += step.busyMs;
				g_panelUse.threads = step.threads;
			}
			use = g_panelUse;
			runs = g_panelRuns;
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset runs"))
		{
			std::lock_guard lock(g_runsMutex);
			g_panelRuns.clear();
			g_panelUse = {};
		}
		if (use.threads > 0 && use.wallMs > 0.0)
			use.busyShare = (float)std::min(1.0, use.busyMs / (use.wallMs * use.threads));
		ImGui::Text("Pool busy: %.1f%% of %d threads over %.2f s", use.busyShare * 100.f, use.threads, use.wallMs / 1000.0);
		std::sort(runs.begin(), runs.end(), [](const JobRun& a, const JobRun& b) { return a.ms > b.ms; });
		if (!runs.empty() && ImGui::BeginTable("jobs_runs", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders
			| ImGuiTableFlags_Resizable))
		{
			ImGui::TableSetupColumn("Job");
			ImGui::TableSetupColumn("Total ms");
			ImGui::TableSetupColumn("By waiters ms");
			ImGui::TableSetupColumn("Chunks");
			ImGui::TableHeadersRow();
			for (const JobRun& r : runs)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(r.job);
				ImGui::TableNextColumn();
				ImGui::Text("%.3f", r.ms);
				ImGui::TableNextColumn();
				ImGui::Text("%.3f", r.waiterMs);
				ImGui::TableNextColumn();
				ImGui::Text("%u", r.chunks);
			}
			ImGui::EndTable();
		}
		ImGui::Separator();

		std::vector<PanelRow> rows;
		{
			std::lock_guard lock(g_ledgerMutex);
			rows = g_panelRows;
		}
		std::sort(rows.begin(), rows.end(), [](const PanelRow& a, const PanelRow& b) { return a.wait.ms > b.wait.ms; });

		const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable
			| ImGuiTableFlags_ScrollY;
		if (ImGui::BeginTable("jobs_waits", 7, flags))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Where");
			ImGui::TableSetupColumn("Thread");
			ImGui::TableSetupColumn("Job");
			ImGui::TableSetupColumn("Total ms");
			ImGui::TableSetupColumn("Waits");
			ImGui::TableSetupColumn("Blocks");
			ImGui::TableSetupColumn("Max ms");
			ImGui::TableHeadersRow();
			for (const PanelRow& r : rows)
			{
				const char* file = r.wait.file ? r.wait.file : "?";
				const char* slash = std::strrchr(file, '/');
				if (const char* back = std::strrchr(file, '\\'); back && (!slash || back > slash))
					slash = back;
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::Text("%s:%u", slash ? slash + 1 : file, r.wait.line);
				if (ImGui::IsItemHovered() && r.wait.function)
					ImGui::SetTooltip("%s", r.wait.function);
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(ToString(r.wait.thread));
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(r.wait.job ? r.wait.job : "?");
				ImGui::TableNextColumn();
				ImGui::Text("%.3f", r.wait.ms);
				ImGui::TableNextColumn();
				ImGui::Text("%u", r.count);
				ImGui::TableNextColumn();
				ImGui::Text("%u", r.wait.blocks);
				ImGui::TableNextColumn();
				ImGui::Text("%.3f", r.maxMs);
			}
			ImGui::EndTable();
		}
		ImGui::End();
#endif
	}
#endif
}
