#include "pch.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/ECS/Systems.h"
#include "SandCastle/Physics/ColliderRenderDebugSystem.h"
#include "SandCastle/Core/Jobs.h"
#include "SandCastle/ECS/Entity.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <thread>
#include <unordered_set>

namespace SandCastle
{
	//Box2D's query filter keeps a shape when its category shares a bit with the
	//query's mask (and its own mask shares one with the query's category: all
	//bits, so only shapes that collide with nothing are skipped, as before). Its
	//tree skips whole branches with no shared bit. The callbacks then apply the
	//engine's stricter test (Bitmask16::Contains: every layer bit of the shape in
	//the mask).
	static b2QueryFilter QueryFor(Bitmask16 mask)
	{
		return b2QueryFilter{ UINT64_MAX, (uint64_t)mask.flags };
	}

	//The Body's entity, set when a Body is added to an entity: queries report it
	template <typename BodyType>
	void Physics::SetBodyEntity(entt::registry& registry, EntityId entity)
	{
		BodyType& body = registry.get<BodyType>(entity);
		body.userData.entityId = entity;
		body.m_onEntity = true;
	}


	//Shapes created through Body/Collider carry the Body's UserData on their Box2D body.
	static Collider::UserData* GetShapeUserData(b2ShapeId shapeId)
	{
		return static_cast<Collider::UserData*>(b2Body_GetUserData(b2Shape_GetBody(shapeId)));
	}

	static uint16_t GetShapeLayer(b2ShapeId shapeId)
	{
		return (uint16_t)b2Shape_GetFilter(shapeId).categoryBits;
	}

	//
	//
	// Box2D on the job pool
	//
	//
	// Box2D calls EnqueueTask with a range of items and FinishTask to wait for it, both on the
	// stepping (main) thread. Each task is one Jobs::ParallelFor in at most `workers` chunks,
	// so at most `workers` callbacks of one task run at once (the pool's threads plus the main
	// thread, which helps in FinishTask). Each running chunk takes a free worker index in
	// [0, workers) from its task's own bitmask.
	//
	// Indices are unique within a task, not across tasks. That is enough for Box2D 3.1.1
	// (checked in vendor/box2d-3.1.1/src): only b2CollideTask, b2FinalizeBodiesTask and
	// b2SensorTask read the index, each is finished before the next is enqueued, and the
	// tasks that can overlap them (b2UpdateTreesTask, b2SplitIslandTask, b2SolverTask) ignore it.
	// Re-check this on a Box2D update.
	//
	// No deadlock with any pool size: the solver enqueues one task per worker, and workers
	// 1..n spin until worker 0 ends the solve; but worker 0 can do every block alone, and
	// FinishTask on worker 0's task (Box2D finishes it first) runs it on the main thread if no
	// pool thread has taken it. Box2D tasks touch no ECS: they are Plain jobs, never EcsReader.

	namespace
	{
		struct Box2DTask
		{
			b2TaskCallback* fn = nullptr;
			void* context = nullptr;
			int workers = 1;
			std::atomic<uint64_t> busy{ 0 }; // worker indices in use by this task's chunks
			JobHandle handle;
		};

		uint32_t TakeWorkerIndex(Box2DTask& t)
		{
			const uint64_t all = t.workers >= 64 ? ~0ull : ((1ull << t.workers) - 1);
			uint64_t busy = t.busy.load(std::memory_order_relaxed);
			for (;;)
			{
				const uint64_t idle = ~busy & all;
				if (idle == 0)
				{
					//Can't happen: a task has at most `workers` chunks
					std::this_thread::yield();
					busy = t.busy.load(std::memory_order_relaxed);
					continue;
				}
				const int index = std::countr_zero(idle);
				if (t.busy.compare_exchange_weak(busy, busy | (1ull << index), std::memory_order_acquire, std::memory_order_relaxed))
					return (uint32_t)index;
			}
		}

		void* EnqueueBox2DTask(b2TaskCallback* fn, int itemCount, int minRange, void* taskContext, void* userContext)
		{
			if (itemCount <= 0)
				return nullptr;
			const int workers = *static_cast<const int*>(userContext);
			//Chunks of at least ceil(itemCount / workers): never more chunks than workers
			const int perWorker = (itemCount + workers - 1) / workers;
			const int chunk = std::max(std::max(minRange, 1), perWorker);
			//A single chunk that Box2D finishes right away: run it here (nullptr = done).
			//Single-item tasks (tree update, island split, solver workers) still go to the
			//pool: Box2D overlaps them with other work.
			if (itemCount > 1 && chunk >= itemCount)
			{
				fn(0, itemCount, 0, taskContext);
				return nullptr;
			}
			auto* t = new Box2DTask();
			t->fn = fn;
			t->context = taskContext;
			t->workers = workers;
			t->handle = Jobs::ParallelFor("Box2D", (size_t)itemCount, (size_t)chunk, [t](size_t begin, size_t end)
				{
					const uint32_t index = TakeWorkerIndex(*t);
					t->fn((int)begin, (int)end, index, t->context);
					t->busy.fetch_and(~(1ull << index), std::memory_order_release);
				});
			return t;
		}

		void FinishBox2DTask(void* userTask, void* userContext)
		{
			(void)userContext;
			auto* t = static_cast<Box2DTask*>(userTask);
			t->handle.Wait();
			delete t;
		}

		int AutoWorkerCount()
		{
			return std::min(4, Jobs::ThreadCount() + 1);
		}
	}

	void Physics::CreateWorld(b2Vec2 gravity)
	{
		m_workers = m_workersAsked > 0 ? m_workersAsked : AutoWorkerCount();
		m_workers = std::clamp(m_workers, 1, 64);
		b2WorldDef def = b2DefaultWorldDef();
		def.gravity = gravity;
		if (m_maxSpeed > 0.f)
			def.maximumLinearSpeed = m_maxSpeed;
		m_worldUnits = b2GetLengthUnitsPerMeter();
		//One worker: Box2D's own serial path, no pool
		if (m_workers > 1)
		{
			def.workerCount = m_workers;
			def.enqueueTask = EnqueueBox2DTask;
			def.finishTask = FinishBox2DTask;
			def.userTaskContext = &m_workers;
		}
		m_world = b2CreateWorld(&def);
	}

	Physics::Physics()
	{
		//Every Body added to an entity knows it (queries report it), on or off
		//Once, even if the singleton is ever made again
		Entity::registry.on_construct<StaticBody>().disconnect<&Physics::SetBodyEntity<StaticBody>>();
		Entity::registry.on_construct<StaticBody>().connect<&Physics::SetBodyEntity<StaticBody>>();
		Entity::registry.on_construct<KinematicBody>().disconnect<&Physics::SetBodyEntity<KinematicBody>>();
		Entity::registry.on_construct<KinematicBody>().connect<&Physics::SetBodyEntity<KinematicBody>>();
		Entity::registry.on_construct<DynamicBody>().disconnect<&Physics::SetBodyEntity<DynamicBody>>();
		Entity::registry.on_construct<DynamicBody>().connect<&Physics::SetBodyEntity<DynamicBody>>();
		//Physics off: no world at all (no Box2D memory, nothing to step)
		if (!s_enabled)
			return;
		CreateWorld(b2Vec2{ 0, -9.81f });
	}
	Physics::~Physics()
	{
		if (B2_IS_NON_NULL(m_world) && b2World_IsValid(m_world))
		{
			b2DestroyWorld(m_world);
		}
	}

	//
	//
	// Physics off
	//
	//

	void Physics::SetEnabled(bool enabled)
	{
		s_enabled = enabled;
		auto physics = Instance();
		if (!enabled && B2_IS_NON_NULL(physics->m_world))
		{
			//Something used physics before Engine::Init turned it off
			LOG_WARN("Physics turned off after its world was made (a Physics call before Engine::Init): destroying it.");
			b2DestroyWorld(physics->m_world);
			physics->m_world = b2_nullWorldId;
			physics->m_workers = 0;
		}
		else if (enabled && B2_IS_NULL(physics->m_world))
		{
			physics->CreateWorld(b2Vec2{ 0, -9.81f });
		}
	}

	void Physics::SetWorkerCount(int workers)
	{
		auto physics = Instance();
		physics->m_workersAsked = std::clamp(workers, 0, 64);
		if (B2_IS_NULL(physics->m_world))
			return; //Off, or not made yet: applies when the world is made
		const int wanted = std::clamp(physics->m_workersAsked > 0 ? physics->m_workersAsked : AutoWorkerCount(), 1, 64);
		if (wanted == physics->m_workers)
			return;
		if (b2World_GetCounters(physics->m_world).bodyCount > 0)
		{
			LOG_WARN("Physics::SetWorkerCount({0}): the world already has bodies, keeping {1} workers. Set it before making bodies (EngineSettings::physicsWorkers).",
				workers, physics->m_workers);
			return;
		}
		physics->RemakeWorld("Physics::SetWorkerCount");
	}

	bool Physics::RemakeWorld(const char* call)
	{
		if (b2World_GetCounters(m_world).bodyCount > 0)
		{
			LOG_WARN("{0}: the world already has bodies, so it can't be remade: ignored. Set it before making bodies (EngineSettings).", call);
			return false;
		}
		//No bodies, so nothing holds the old world's ids: remake it, keeping gravity
		const b2Vec2 gravity = b2World_GetGravity(m_world);
		b2DestroyWorld(m_world);
		CreateWorld(gravity);
		return true;
	}

	void Physics::SetLengthUnitsPerMeter(float unitsPerMeter)
	{
		if (!(unitsPerMeter > 0.f) || !std::isfinite(unitsPerMeter))
		{
			LOG_WARN("Physics::SetLengthUnitsPerMeter({0}): must be above 0, keeping {1}.", unitsPerMeter, b2GetLengthUnitsPerMeter());
			return;
		}
		auto physics = Instance();
		const float before = b2GetLengthUnitsPerMeter();
		if (B2_IS_NULL(physics->m_world))
		{
			//Off: nothing to remake, Box2D's global is all there is
			b2SetLengthUnitsPerMeter(unitsPerMeter);
			return;
		}
		if (unitsPerMeter == physics->m_worldUnits)
		{
			b2SetLengthUnitsPerMeter(unitsPerMeter);
			return;
		}
		if (b2World_GetCounters(physics->m_world).bodyCount > 0)
		{
			LOG_WARN("Physics::SetLengthUnitsPerMeter({0}): the world already has bodies, keeping {1} units a meter. Set it before making bodies (EngineSettings::physicsUnitsPerMeter).",
				unitsPerMeter, physics->m_worldUnits);
			return;
		}
		//The world reads the units when it's made (speed cap, contact settings)
		b2SetLengthUnitsPerMeter(unitsPerMeter);
		if (!physics->RemakeWorld("Physics::SetLengthUnitsPerMeter"))
			b2SetLengthUnitsPerMeter(before);
	}

	float Physics::GetLengthUnitsPerMeter()
	{
		return b2GetLengthUnitsPerMeter();
	}

	void Physics::SetMaximumSpeed(float unitsPerSecond)
	{
		auto physics = Instance();
		physics->m_maxSpeed = unitsPerSecond > 0.f && std::isfinite(unitsPerSecond) ? unitsPerSecond : 0.f;
		if (B2_IS_NULL(physics->m_world))
			return; //Off, or not made yet: applies when the world is made
		b2World_SetMaximumLinearSpeed(physics->m_world,
			physics->m_maxSpeed > 0.f ? physics->m_maxSpeed : 400.f * physics->m_worldUnits);
	}

	float Physics::GetMaximumSpeed()
	{
		auto physics = Instance();
		if (B2_IS_NON_NULL(physics->m_world))
			return b2World_GetMaximumLinearSpeed(physics->m_world);
		return physics->m_maxSpeed > 0.f ? physics->m_maxSpeed : 400.f * b2GetLengthUnitsPerMeter();
	}

	void Physics::SetDefaultSleepThreshold(float unitsPerSecond)
	{
		Instance()->m_sleepThreshold = unitsPerSecond > 0.f && std::isfinite(unitsPerSecond) ? unitsPerSecond : 0.f;
	}

	float Physics::GetDefaultSleepThreshold()
	{
		const float threshold = Instance()->m_sleepThreshold;
		return threshold > 0.f ? threshold : b2DefaultBodyDef().sleepThreshold;
	}

	int Physics::GetWorkerCount()
	{
		auto physics = Instance();
		return B2_IS_NULL(physics->m_world) ? 0 : physics->m_workers;
	}

	bool Physics::IsEnabled()
	{
		return s_enabled;
	}

	void Physics::ReportOff(const char* call)
	{
		if (s_reportedOff)
			return;
		s_reportedOff = true;
		LOG_ERROR("Physics is off (EngineSettings::physics = false): {0} ignored. Later physics calls are ignored too, without this error.", call);
	}

	bool Physics::World(b2WorldId& world, const char* call)
	{
		world = Instance()->m_world;
		if (s_enabled && B2_IS_NON_NULL(world))
			return true;
		ReportOff(call);
		return false;
	}

	//
	//
	// Raycasts
	//
	//

	struct RaycastContext
	{
		RaycastResult* result;
		std::vector<RaycastResult>* results;
		Vec2f start;
		Bitmask16 mask;
	};

	static RaycastResult MakeRaycastResult(b2ShapeId shapeId, b2Vec2 point, b2Vec2 normal, Vec2f start, uint16_t layer)
	{
		RaycastResult result;
		Collider::UserData* data = GetShapeUserData(shapeId);
		if (data != nullptr)
		{
			result.entityId = data->entityId;
		}
		result.point = point;
		result.normal = normal;
		result.distance = Vec::Distance((Vec2f)point, start);
		result.hit = true;
		result.layer = layer;
		return result;
	}

	static float RaycastClosestCallback(b2ShapeId shapeId, b2Vec2 point, b2Vec2 normal, float fraction, void* context)
	{
		RaycastContext* ctx = static_cast<RaycastContext*>(context);

		//Shape is not contained in the collision mask: skip it and keep the ray at full length
		uint16_t layer = GetShapeLayer(shapeId);
		if (!ctx->mask.Contains(layer))
			return -1.f;

		//Store the hit and clip the ray, so only closer shapes can override the result
		*ctx->result = MakeRaycastResult(shapeId, point, normal, ctx->start, layer);
		return fraction;
	}

	static float RaycastAllCallback(b2ShapeId shapeId, b2Vec2 point, b2Vec2 normal, float fraction, void* context)
	{
		RaycastContext* ctx = static_cast<RaycastContext*>(context);

		uint16_t layer = GetShapeLayer(shapeId);
		if (!ctx->mask.Contains(layer))
			return -1.f;

		ctx->results->emplace_back(MakeRaycastResult(shapeId, point, normal, ctx->start, layer));
		return 1.f;
	}

	void Physics::RaycastClosest(RaycastResult& result, Vec2f start, Vec2f end, Bitmask16 mask)
	{
		b2WorldId world;
		if (!World(world, "Physics::RaycastClosest"))
			return;
		RaycastContext ctx{ &result, nullptr, start, mask };
		b2Vec2 translation{ end.x - start.x, end.y - start.y };
		b2World_CastRay(world, start, translation, QueryFor(mask), RaycastClosestCallback, &ctx);
	}

	void Physics::RaycastAll(std::vector<RaycastResult>& results, Vec2f start, Vec2f end, Bitmask16 mask)
	{
		b2WorldId world;
		if (!World(world, "Physics::RaycastAll"))
			return;
		RaycastContext ctx{ nullptr, &results, start, mask };
		b2Vec2 translation{ end.x - start.x, end.y - start.y };
		b2World_CastRay(world, start, translation, QueryFor(mask), RaycastAllCallback, &ctx);
	}

	//Overlap queries report bodies, but Box2D reports shapes: a multi-shape
	//body (hulls, offset colliders, Polygon2D pieces) would show up once per
	//overlapping shape. A one-shape body can't repeat; the others are recorded
	//the first time they are reported.
	using SeenBodies = std::unordered_set<uint64_t>;
	static bool AlreadyReported(SeenBodies& seen, b2BodyId body)
	{
		if (b2Body_GetShapeCount(body) <= 1)
			return false;
		return !seen.insert(b2StoreBodyId(body)).second;
	}

	//
	//
	// Circle overlap
	//
	//

	struct CircleOverlapContext
	{
		std::vector<OverlapResult>* results;
		SeenBodies seen;
		Vec2f pos;
		Bitmask16 mask;
	};

	static bool CircleOverlapCallback(b2ShapeId shapeId, void* context)
	{
		CircleOverlapContext* ctx = static_cast<CircleOverlapContext*>(context);

		uint16_t layer = GetShapeLayer(shapeId);
		if (!ctx->mask.Contains(layer))
			return true;

		Collider::UserData* data = GetShapeUserData(shapeId);
		if (data == nullptr)
			return true;

		if (AlreadyReported(ctx->seen, b2Shape_GetBody(shapeId)))
			return true;

		//Distance between the circle center and the shape's body origin
		Vec2f bodyPos = b2Body_GetPosition(b2Shape_GetBody(shapeId));
		float distance = Vec::Distance(bodyPos, ctx->pos);

		ctx->results->emplace_back(OverlapResult(data->entityId, distance, Bitmask16(layer)));

		// Continue the query.
		return true;
	}

	void Physics::CircleOverlap(std::vector<OverlapResult>& results, Vec2f pos, float radius, Bitmask16 mask)
	{
		b2WorldId world;
		if (!World(world, "Physics::CircleOverlap"))
			return;
		CircleOverlapContext ctx{ &results, {}, pos, mask };
		b2Vec2 center = pos;
		b2ShapeProxy proxy = b2MakeProxy(&center, 1, radius);
		b2World_OverlapShape(world, &proxy, QueryFor(mask), CircleOverlapCallback, &ctx);
	}

	//
	//
	// Point inside
	//
	//

	struct PointInsideContext
	{
		std::vector<OverlapResult>* results;
		SeenBodies seen;
		Vec2f point;
		Bitmask16 mask;
	};

	static bool PointInsideCallback(b2ShapeId shapeId, void* context)
	{
		PointInsideContext* ctx = static_cast<PointInsideContext*>(context);

		uint16_t layer = GetShapeLayer(shapeId);
		if (!ctx->mask.Contains(layer))
			return true;

		//The broad phase only matched AABBs, test the actual shape
		if (!ShapeOverlapsPoint(shapeId, ctx->point))
			return true;

		Collider::UserData* data = GetShapeUserData(shapeId);
		if (data == nullptr)
			return true;

		if (AlreadyReported(ctx->seen, b2Shape_GetBody(shapeId)))
			return true;

		ctx->results->emplace_back(OverlapResult(data->entityId, 0, Bitmask16(layer)));

		// Continue the query.
		return true;
	}

	void Physics::PointInside(std::vector<OverlapResult>& results, Vec2f pos, Bitmask16 mask)
	{
		b2WorldId world;
		if (!World(world, "Physics::PointInside"))
			return;
		PointInsideContext ctx{ &results, {}, pos, mask };
		b2AABB aabb;
		aabb.lowerBound = pos - 0.01f;
		aabb.upperBound = pos + 0.01f;
		b2World_OverlapAABB(world, aabb, QueryFor(mask), PointInsideCallback, &ctx);
	}

	//
	//
	// Body overlap
	//
	//

	struct BodyOverlapContext
	{
		std::vector<OverlapResult>* results;
		SeenBodies seen;
		Body* body;
		Bitmask16 mask;
	};

	static bool BodyOverlapCallback(b2ShapeId shapeId, void* context)
	{
		BodyOverlapContext* ctx = static_cast<BodyOverlapContext*>(context);

		uint16_t layer = GetShapeLayer(shapeId);
		if (!ctx->mask.Contains(layer))
			return true;

		//Don't report the queried body itself
		b2BodyId candidate = b2Shape_GetBody(shapeId);
		b2BodyId self = ctx->body->GetB2Body();
		if (B2_ID_EQUALS(candidate, self))
			return true;

		//The broad phase only matched AABBs, test the candidate shape against the body's colliders
		b2ShapeProxy proxy = GetShapeProxy(shapeId);
		b2Transform transform = b2Body_GetTransform(candidate);
		bool collide = false;
		const std::vector<sptr<Collider>>* colliders = ctx->body->GetColliders();
		for (auto& collider : *colliders)
		{
			if (collider->ProxyOverlap(proxy, transform))
			{
				collide = true;
				break;
			}
		}
		if (!collide)
			return true;

		Collider::UserData* data = GetShapeUserData(shapeId);
		if (data == nullptr)
			return true;

		if (AlreadyReported(ctx->seen, candidate))
			return true;

		float distance = Vec::Distance((Vec2f)b2Body_GetPosition(self), (Vec2f)transform.p);
		ctx->results->emplace_back(OverlapResult(data->entityId, distance, Bitmask16(layer)));

		// Continue the query.
		return true;
	}

	void Physics::BodyOverlap(std::vector<OverlapResult>& results, Body* body, Bitmask16 mask)
	{
		b2WorldId world;
		if (!World(world, "Physics::BodyOverlap"))
			return;
		if (B2_IS_NULL(body->GetB2Body()))
			return;
		BodyOverlapContext ctx{ &results, {}, body, mask };
		b2World_OverlapAABB(world, body->GetAABB(), QueryFor(mask), BodyOverlapCallback, &ctx);
	}

	//
	//
	// Misc
	//
	//

	int Physics::GetBodyCount()
	{
		b2WorldId world;
		if (!World(world, "Physics::GetBodyCount"))
			return 0;
		return b2World_GetCounters(world).bodyCount;
	}

	void Physics::Step(float deltaTime)
	{
		b2WorldId world;
		if (!World(world, "Physics::Step"))
			return;
		auto physics = Instance();
		b2World_Step(world, deltaTime, physics->m_subSteps);
		physics->m_steps++;
		physics->m_totalStepMs += b2World_GetProfile(world).step;
		physics->m_stepSignal.Send(deltaTime);
	}

	PhysicsStats Physics::GetStats()
	{
		PhysicsStats stats;
		auto physics = Instance();
		stats.steps = physics->m_steps;
		stats.totalStepMs = physics->m_totalStepMs;
		//Physics off: zeros, without World()'s error (a debug panel polls this)
		if (!s_enabled || B2_IS_NULL(physics->m_world) || !b2World_IsValid(physics->m_world))
			return stats;
		b2WorldId world = physics->m_world;
		b2Profile profile = b2World_GetProfile(world);
		stats.stepMs = profile.step;
		stats.collideMs = profile.collide;
		stats.solveMs = profile.solve;
		b2Counters counters = b2World_GetCounters(world);
		stats.bodies = counters.bodyCount;
		stats.shapes = counters.shapeCount;
		stats.contacts = counters.contactCount;
		stats.islands = counters.islandCount;
		stats.awakeBodies = b2World_GetAwakeBodyCount(world);
		return stats;
	}

	void Physics::SetStepRate(float hz)
	{
		//NaN fails both comparisons: keep the current rate
		if (!(hz >= 1.f) && !(hz < 1.f))
		{
			LOG_WARN("Physics::SetStepRate: invalid rate, keeping {0} Hz", Instance()->m_stepRate);
			return;
		}
		Instance()->m_stepRate = hz < 1.f ? 1.f : (hz > 1000.f ? 1000.f : hz);
	}

	float Physics::GetStepRate()
	{
		return Instance()->m_stepRate;
	}

	float Physics::GetStepTime()
	{
		return 1.f / Instance()->m_stepRate;
	}

	Signal<float>* Physics::GetStepSignal()
	{
		return &Instance()->m_stepSignal;
	}

	void Physics::SetSubStepCount(int subSteps)
	{
		Instance()->m_subSteps = subSteps < 1 ? 1 : subSteps;
	}

	int Physics::GetSubStepCount()
	{
		return Instance()->m_subSteps;
	}

	void Physics::SetGravity(Vec2f gravity)
	{
		b2WorldId world;
		if (!World(world, "Physics::SetGravity"))
			return;
		b2World_SetGravity(world, gravity);
	}

	Vec2f Physics::GetGravity()
	{
		b2WorldId world;
		if (!World(world, "Physics::GetGravity"))
			return Vec2f(0, 0);
		return b2World_GetGravity(world);
	}

	void Physics::DrawColliders(bool draw)
	{
		if (!s_enabled)
		{
			ReportOff("Physics::DrawColliders");
			return;
		}
		if (draw)
		{
			Systems::Push<ColliderRenderDebugSystem>();
		}
		else
		{
			Systems::Remove<ColliderRenderDebugSystem>();
		}
	}

	b2WorldId Physics::GetB2World()
	{
		b2WorldId world;
		World(world, "Physics::GetB2World");
		return world;
	}
}
