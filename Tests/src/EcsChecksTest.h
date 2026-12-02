#pragma once

#include <SandCastle.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

// Dev-build ECS checks (SC_ECS_CHECKS) test suite. Runs headless: no Engine::Init, no window.
// A test handler replaces the stop (break or abort), so each failure is counted instead. Expect the
// failures tested on purpose to be logged as errors ("ECS check failed: ...").

namespace EcsChecksTests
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

	struct Tag { int v = 0; };
	struct Pair { int a = 0; float b = 0.f; };
	struct Five { int a = 0, b = 0, c = 0, d = 0, e = 0; };
	struct Lone { int v = 0; }; // no entity has it

	static std::atomic<int> stops = 0;
	static std::mutex messageMutex;
	static std::string lastMessage;

	inline void OnStop(const char* message)
	{
		std::lock_guard lock(messageMutex);
		lastMessage = message;
		stops++;
	}

	inline std::string LastMessage()
	{
		std::lock_guard lock(messageMutex);
		return lastMessage;
	}

	inline bool Has(const std::string& text, const char* part)
	{
		return text.find(part) != std::string::npos;
	}

	// A reader job that has finished but is not waited: it stays live.
	inline SandCastle::JobHandle LiveReader()
	{
		using namespace SandCastle;
		JobHandle h = Jobs::Run("test.ecs.reader", [] {}, JobKind::EcsReader);
		while (!h.Done())
			std::this_thread::yield();
		return h;
	}

	// Run fn as a job and wait it, making sure it ran on a pool thread (a waiter may run the job itself).
	template<typename Fn>
	void RunOnPool(const char* name, Fn fn, SandCastle::JobKind kind = SandCastle::JobKind::Plain)
	{
		SandCastle::JobHandle h = SandCastle::Jobs::Run(name, fn, kind);
		while (!h.Done())
			std::this_thread::yield();
		h.Wait();
	}
}

inline void EcsChecksTest()
{
	using namespace SandCastle;
	using namespace EcsChecksTests;

	Log::Instance()->Init();
	LOG_INFO("--ECS checks test suite--");

#ifndef SC_ECS_CHECKS
	LOG_WARN("SC_ECS_CHECKS is not defined in this build (Distrib?): nothing to test.");
#else
	Entity::SetEcsCheckFailHandler(&OnStop);
	Jobs::Start(2);

	// On the main thread with no live reader, every change passes.
	{
		Entity e = Entity::Create();
		e.Add<Tag>();
		e.Add<Pair>(1, 2.f);
		(void)e.AddGet<Five>(1, 2, 3, 4, 5);
		e.Remove<Tag>();
		Entity::DestroyAll<Five>();
		Entity f = Entity::Create();
		f.Destroy();
		Check(stops == 0, "main thread, no live reader: no stop");
	}

	// A live (finished, not waited) reader stops every change, with the call site and the reader.
	{
		Entity e = Entity::Create();
		JobHandle reader = LiveReader();

		int before = stops;
		e.Add<Tag>();
		std::string msg = LastMessage();
		Check(stops == before + 1, "Add while a reader is live stops");
		Check(Has(msg, "Entity::Add at EcsChecksTest.h:"), "the error names Add and its call site");
		Check(Has(msg, "\"test.ecs.reader\""), "the error names the live reader");
		Check(Has(msg, "run at EcsChecksTest.h:"), "the error says where the reader was run");

		before = stops;
		e.Add<Pair>(1, 2.f);
		Check(stops == before + 1 && Has(LastMessage(), "Entity::Add at EcsChecksTest.h:"),
			"Add with arguments: stops, call site known");

		before = stops;
		(void)e.AddGet<Five>(1, 2, 3, 4, 5);
		Check(stops == before + 1 && Has(LastMessage(), "Entity::AddGet"), "AddGet with 5 arguments stops");

		before = stops;
		e.Remove<Tag>();
		Check(stops == before + 1 && Has(LastMessage(), "Entity::Remove"), "Remove while a reader is live stops");

		before = stops;
		Entity::DestroyAll<Lone>();
		Check(stops == before + 1 && Has(LastMessage(), "Entity::DestroyAll at EcsChecksTest.h:"),
			"DestroyAll while a reader is live stops");

		before = stops;
		Entity c = Entity::Create();
		msg = LastMessage();
		Check(stops == before + 1 && Has(msg, "Entity::Create"), "Create while a reader is live stops");
		Check(Has(msg, "Entity::Create at EcsChecksTest.h:"), "Create's call site, from the debug symbols (.pdb)");

		before = stops;
		c.Destroy();
		Check(stops == before + 1 && Has(LastMessage(), "Entity::Destroy"), "Destroy while a reader is live stops");

		// After the wait, changes pass again.
		Jobs::WaitEcsReaders();
		before = stops;
		Entity d = Entity::Create();
		d.Add<Tag>();
		d.Remove<Tag>();
		d.Destroy();
		Check(stops == before, "after WaitEcsReaders: no stop");

		// The handle's own Wait ends the reader too.
		JobHandle r2 = LiveReader();
		before = stops;
		Entity::Create().Destroy();
		Check(stops == before + 2, "a second reader stops changes again");
		r2.Wait();
		before = stops;
		Entity::Create().Destroy();
		Check(stops == before, "after the handle's Wait: no stop");
		(void)reader;
	}

	// A job (any kind) never changes the registry: off the main thread, Add and Create stop.
	{
		Entity e = Entity::Create();
		int before = stops;
		RunOnPool("test.ecs.writer", [&] { e.Add<Tag>(); });
		std::string msg = LastMessage();
		Check(stops == before + 1, "Add from a job stops");
		Check(Has(msg, "off the main thread"), "the error says it runs off the main thread");
		Check(!Has(msg, "is live"), "a plain job is not reported as a live reader");

		before = stops;
		RunOnPool("test.ecs.creator", [] { Entity::Create(); });
		Check(stops == before + 1 && Has(LastMessage(), "Entity::Create"), "Create from a job stops");

		before = stops;
		RunOnPool("test.ecs.reader.writes", [&] { e.Remove<Tag>(); }, JobKind::EcsReader);
		msg = LastMessage();
		Check(stops == before + 1 && Has(msg, "off the main thread") && Has(msg, "test.ecs.reader.writes"),
			"a reader that writes: both reasons");
		e.Destroy();
	}

	Jobs::Stop();
	Entity::SetEcsCheckFailHandler(nullptr);
	Entity::registry.clear();
#endif

	LOG_INFO("--ECS checks: {0} passed, {1} failed--", passed, failed);
}
