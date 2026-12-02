#pragma once

#include <SandCastle.h>
#include <thread>
#include <utility>

// Automatic pool warming (Entity::WarmAll) test suite.
// Runs headless: no Engine::Init, no window. Expect one "read off the main thread" error
// in Debug (the cold-storage check, tested on purpose); none in Release.

namespace PoolWarmTests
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

	// Each type is reached through one Entity template only, so each proves that template lists it.
	struct ViaView { int v = 0; };
	struct ViaViewOther { int v = 0; };
	struct ViaViewExcluded { int v = 0; };
	struct ViaAdd { int v = 0; };
	struct ViaAddGet { int v = 0; };
	struct ViaGet { int v = 0; };
	struct ViaGetNoCheck { int v = 0; };
	struct ViaRemove { int v = 0; };
	struct ViaGetFirst { int v = 0; };
	struct ViaDestroyAll { int v = 0; };
	struct ViaCountOf { int v = 0; };
	struct ViaConst { int v = 0; };
	struct Cold { int v = 0; };

	template<typename T>
	bool Exists()
	{
		return std::as_const(SandCastle::Entity::registry).storage<T>() != nullptr;
	}
}

// Never called: its templates are instantiated at compile time, which is all the listing needs.
void PoolWarmNeverCalled()
{
	using namespace SandCastle;
	using namespace PoolWarmTests;
	Entity e = Entity::Create();
	(void)Entity::View<ViaView, ViaViewOther>(entt::exclude<ViaViewExcluded>);
	e.Add<ViaAdd>();
	(void)e.AddGet<ViaAddGet>();
	(void)e.Get<ViaGet>();
	(void)e.GetNoCheck<ViaGetNoCheck>();
	e.Remove<ViaRemove>();
	(void)Entity::GetFirst<ViaGetFirst>();
	Entity::DestroyAll<ViaDestroyAll>();
	(void)e.CountOf<ViaCountOf>();
	(void)Entity::View<const ViaConst>();
	(void)e.Get<Cold>();
}

inline void PoolWarmTest()
{
	using namespace SandCastle;
	using namespace PoolWarmTests;

	Log::Instance()->Init();
	LOG_INFO("--Pool warming test suite--");

	Check(Entity::IsMainThread(), "main() runs on the main thread");
	Check(Entity::WarmCount() >= 13, "every touched type is listed at program start");
	Check(!Exists<ViaView>() && !Exists<ViaGet>() && !Exists<ViaConst>(), "no storage before WarmAll");

	Entity::WarmAll();

	Check(Exists<ViaView>(), "View lists its first type");
	Check(Exists<ViaViewOther>(), "View lists its other types");
	Check(Exists<ViaViewExcluded>(), "View lists its excluded types");
	Check(Exists<ViaAdd>(), "Add lists its type");
	Check(Exists<ViaAddGet>(), "AddGet lists its type");
	Check(Exists<ViaGet>(), "Get lists its type");
	Check(Exists<ViaGetNoCheck>(), "GetNoCheck lists its type");
	Check(Exists<ViaRemove>(), "Remove lists its type");
	Check(Exists<ViaGetFirst>(), "GetFirst lists its type");
	Check(Exists<ViaDestroyAll>(), "DestroyAll lists its type");
	Check(Exists<ViaCountOf>(), "CountOf lists its type");
	Check(Exists<ViaConst>(), "a const type warms its plain storage");
	Check(Exists<Transform>() && Exists<SpriteRender>(), "engine components are listed too");

	// Warming twice is harmless: same storages, same count.
	const auto* before = std::as_const(Entity::registry).storage<ViaGet>();
	const size_t count = Entity::WarmCount();
	Entity::WarmAll();
	Check(before == std::as_const(Entity::registry).storage<ViaGet>(), "a second WarmAll keeps the storages");
	Check(count == Entity::WarmCount(), "a second WarmAll lists nothing new");

	// A task reading warm storages off the main thread: no pool is created, no error.
	Entity e = Entity::Create();
	e.Add<ViaAdd>();
	bool workerOk = false;
	bool workerMain = true;
	std::thread worker([&]()
		{
			workerMain = Entity::IsMainThread();
			int seen = 0;
			for (auto entity : Entity::View<ViaAdd>(entt::exclude<ViaViewExcluded>))
			{
				(void)entity;
				seen++;
			}
			workerOk = seen == 1 && Entity(e.GetId()).Get<ViaAdd>() != nullptr;
		});
	worker.join();
	Check(!workerMain, "a std::thread is not the main thread");
	Check(workerOk, "a task reads warm storages");

	// The Debug check: drop a storage, then read it off the main thread.
	Entity::registry.reset(entt::type_hash<Cold>::value());
	bool coldNull = false;
	std::thread coldReader([&]()
		{
#ifdef _DEBUG
			LOG_INFO("Expect one error about PoolWarmTests::Cold next:");
#endif
			coldNull = Entity(e.GetId()).Get<Cold>() == nullptr;
		});
	coldReader.join();
	Check(coldNull, "a cold read off the main thread creates nothing");
	Check(!Exists<Cold>(), "the cold storage still doesn't exist");

	e.Destroy();
	LOG_INFO("--Pool warming: {0} passed, {1} failed--", passed, failed);
}
