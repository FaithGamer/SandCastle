#pragma once

#include "SandCastle/Internal/Singleton.h"
#include "SandCastle/Core/Bitmask.h"
#include "SandCastle/Core/Signal.h"
#include "SandCastle/Physics/Body.h"

namespace SandCastle
{
	/// @brief What the physics world did, from Physics::GetStats. Times are in milliseconds of
	/// real (wall-clock) time, counts are the world's now.
	struct PhysicsStats
	{
		/// The last world step's time, the whole of b2World_Step (b2Profile::step): its
		/// collide and solve phases and the rest. 0 before the first step.
		float stepMs = 0.f;
		/// The last step's contact update (b2Profile::collide), part of stepMs.
		float collideMs = 0.f;
		/// The last step's solver (b2Profile::solve), part of stepMs.
		float solveMs = 0.f;
		/// World steps taken since the start (every Physics::Step). Physics steps at its own rate,
		/// so a frame takes 0, 1 or more: diff this between two frames for the frame's count.
		long long steps = 0;
		/// Sum of every step's stepMs since the start: diff it between two frames (with `steps`)
		/// for the frame's physics time, or the average step.
		double totalStepMs = 0.0;
		/// Bodies in the world, static ones included (b2Counters::bodyCount).
		int bodies = 0;
		/// Bodies awake now: the ones the next step simulates (b2World_GetAwakeBodyCount).
		int awakeBodies = 0;
		/// Shapes (colliders' Box2D shapes) in the world.
		int shapes = 0;
		/// Contacts: pairs of shapes whose bounds touch, touching or not.
		int contacts = 0;
		/// Islands: groups of bodies touching or jointed, which sleep and wake together.
		int islands = 0;
	};

	/// @brief Everything for collision and physics.
	/// Currently doesn't take into consideration different worlds.
	///
	/// Stepping: the PhysicsSystem steps the world at its own rate (SetStepRate,
	/// EngineSettings::physicsStepRate, default 60 Hz), apart from Systems' fixed
	/// step, and interpolates the rendered Transforms between the last two steps.
	/// Box2D runs each step on the job pool with SetWorkerCount workers (default
	/// min(4, pool threads + 1)), the main thread one of them.
	///
	/// Physics off (EngineSettings::physics = false): no Box2D world and no
	/// PhysicsSystem. Every call that needs the world (queries, Step, gravity,
	/// GetB2World, DrawColliders, creating a Body) does nothing and logs one error,
	/// the first time. Settings that don't need the world (step rate, sub-steps,
	/// layers) still work, and GetStats returns zeros without an error.
	class Physics : public Singleton<Physics>
	{
	public:
		Physics();
		~Physics();

		/// Queries (raycasts, overlaps) report the shapes whose every layer bit is in `mask`
		/// (Bitmask16::Contains). Box2D's broad phase skips the shapes that share no bit with it
		/// before the engine's exact test. Each result's entityId is the body's entity, set when
		/// the body is added to an entity (see Collider::UserData).
		static void RaycastClosest(RaycastResult& result, Vec2f start, Vec2f end, Bitmask16 mask = 65535);
		static void RaycastAll(std::vector<RaycastResult>& results, Vec2f start, Vec2f end, Bitmask16 mask = 65535);
		static void CircleOverlap(std::vector<OverlapResult>& results, Vec2f pos, float radius, Bitmask16 mask = 65535);
		static void PointInside(std::vector<OverlapResult>& results, Vec2f pos, Bitmask16 mask = 65535);
		static void BodyOverlap(std::vector<OverlapResult>& results, Body* body, Bitmask16 mask = 65535);
		static int GetBodyCount();
		/// @brief Box2D's figures: the last world step's time (b2World_GetProfile), the world's
		/// bodies, awake bodies, shapes, contacts and islands (b2World_GetCounters,
		/// b2World_GetAwakeBodyCount), and steps taken so far. The times describe the last
		/// Physics::Step, which is the last step the PhysicsSystem took: physics steps at its own
		/// rate (SetStepRate), so a frame may take none (the figures are then an earlier frame's)
		/// or several (only the last one is in stepMs; `steps` and `totalStepMs` count them all).
		/// Main thread only, like the rest of Physics: never from a job or a Box2D worker. Fine in
		/// GetStepSignal's listeners (the step just taken is in it). Physics off: all zeros, no error.
		static PhysicsStats GetStats();

		/// @brief Advance the simulation by deltaTime seconds (moves DynamicBody
		/// instances), then send GetStepSignal(). Called automatically by the
		/// PhysicsSystem at the step rate; call it manually only without the
		/// Systems loop (headless tests, tools).
		static void Step(float deltaTime);
		/// @brief Physics steps per second (default 60, EngineSettings::physicsStepRate,
		/// JSON "physics_step_hz"). Independent of Systems' fixed step. Can be changed
		/// at runtime: it applies from the next frame. Clamped to [1, 1000].
		/// Lower rates are cheaper per second but react later (up to one step of visual
		/// latency through the interpolation) and settle less well.
		static void SetStepRate(float hz);
		static float GetStepRate();
		/// @brief Seconds per step: 1 / GetStepRate(), unscaled. Each step simulates
		/// GetStepTime() * Time::GetTimeScale() seconds.
		static float GetStepTime();
		/// @brief Sent after every world step (Step, so every step the PhysicsSystem
		/// takes), with the step's simulated seconds. Box2D's per-step results
		/// (b2World_GetContactEvents, GetStats' times, ...) are only valid until
		/// the next step: read them here. Forces applied between two steps add up
		/// until the next one; per-step forces go here too.
		/// Not sent while physics is off.
		static Signal<float>* GetStepSignal();
		/// @brief False when the game turned physics off (EngineSettings::physics = false).
		static bool IsEnabled();
		/// @brief World gravity in units per second squared, applied to DynamicBody instances. Default {0, -9.81}.
		/// In the world's units: at 32 units a meter, Earth's gravity is {0, -9.81 * 32}.
		/// EngineSettings::physicsGravity (JSON "physics_gravity") sets it at Engine::Init.
		static void SetGravity(Vec2f gravity);
		static Vec2f GetGravity();
		/// @brief Solver sub-steps per Step call (default 4). More = more accurate stacks/contacts, more CPU.
		static void SetSubStepCount(int subSteps);
		static int GetSubStepCount();
		/// @brief Box2D workers: threads that step the world, the main thread included; the
		/// others are borrowed from the job pool (Jobs) during Step. 0 = automatic:
		/// min(4, Jobs::ThreadCount() + 1). 1 = Box2D on the main thread only. Clamped to [0, 64].
		/// EngineSettings::physicsWorkers (JSON "physics_workers") sets it at Engine::Init.
		/// The world is remade to apply it, so it only applies while the world has no bodies
		/// (else a warning, and the count stays). Box2D gains little past 4 (one big island
		/// stays partly serial).
		static void SetWorkerCount(int workers);
		/// @brief The world's Box2D workers (1 = main thread only). 0 while physics is off.
		static int GetWorkerCount();
		/// @brief World length units per meter (Box2D's b2SetLengthUnitsPerMeter): 32 for a game in
		/// pixels at 32 px a meter. Box2D's tolerances (linear slop), its default sleep threshold and
		/// speed cap follow it. Default 1. Like SetWorkerCount it remakes the world, so it only
		/// applies while the world has no bodies (else a warning, and the units stay).
		/// EngineSettings::physicsUnitsPerMeter (JSON "physics_units_per_meter") sets it at Engine::Init.
		/// It is Box2D's global: b2SetLengthUnitsPerMeter before Engine::Init does the same.
		static void SetLengthUnitsPerMeter(float unitsPerMeter);
		static float GetLengthUnitsPerMeter();
		/// @brief Fastest a body may move, in units per second (b2World_SetMaximumLinearSpeed).
		/// 0 = Box2D's default, 400 meters a second (400 * GetLengthUnitsPerMeter()).
		/// EngineSettings::physicsMaxSpeed (JSON "physics_max_speed") sets it at Engine::Init.
		static void SetMaximumSpeed(float unitsPerSecond);
		static float GetMaximumSpeed();
		/// @brief Sleep threshold given to bodies made from now on, in units per second: a body
		/// slower than this for half a second may sleep, and Box2D sleeps a whole island (a pile of
		/// touching bodies) or none of it. 0 = Box2D's default, 0.05 meters a second
		/// (0.05 * GetLengthUnitsPerMeter(): 1.6 at 32). Raise it when deep piles never settle;
		/// DynamicBody::SetSleepThreshold changes one body. Bodies already made keep theirs.
		/// EngineSettings::physicsSleepThreshold (JSON "physics_sleep_threshold") sets it at Engine::Init.
		static void SetDefaultSleepThreshold(float unitsPerSecond);
		/// @brief The threshold new bodies get (Box2D's default when none was set).
		static float GetDefaultSleepThreshold();

		/// @brief Add a collision layer with a custom name
		/// Generally call this method a bunch of time before launching the engine and creating Bodies
		/// @param layerName
		static void AddLayer(String layerName)
		{
			Instance()->m_layers.AddFlag(layerName);
		}
		/// @brief Create a bitmask for the given collision layers.
		/// Layers must have been added first using AddLayer.
		/// @return Bitmask16 of layers
		template <typename ...Str>
		static Bitmask16 GetLayerMask(Str... layers)
		{
			return Instance()->m_layers.GetMask(layers...);
		}

		/// @brief Show or hide every collider's outline (ColliderRenderDebugSystem): Box2D's own debug
		/// draw of the world, as thin colored quads on the "DebugLayer", each frame. Colors are
		/// Box2D's (static, kinematic, awake and sleeping bodies differ). It shows where the last
		/// physics step left the bodies (a DynamicBody's sprite is interpolated, so it may trail by
		/// up to one step). For bounds, contacts, and line width: Systems::Get<ColliderRenderDebugSystem>().
		/// @param draw
		static void DrawColliders(bool draw);
		/// @brief Underlying Box2D world id (advanced usage: joints, stepping, etc.).
		/// b2_nullWorldId while physics is off: don't pass it to Box2D.
		static b2WorldId GetB2World();
	private:
		friend Engine;
		friend Body;
		friend Singleton<Physics>;

		/// Engine::Init only, before the world is used: turns physics off (destroys
		/// the world if something already made one) or back on.
		static void SetEnabled(bool enabled);
		/// The world, or false (and one error, the first time) while physics is off.
		static bool World(b2WorldId& world, const char* call);
		static void ReportOff(const char* call);
		/// Make the world with the asked worker count (m_workersAsked), wired to Jobs.
		void CreateWorld(b2Vec2 gravity);
		/// EnTT on_construct hook (Physics.cpp): a body added to an entity takes its id.
		template <typename BodyType>
		static void SetBodyEntity(entt::registry& registry, EntityId entity);
		/// Destroy and remake the world (no bodies in it), keeping gravity; false (and a warning
		/// naming `call`) when it has bodies.
		bool RemakeWorld(const char* call);

		inline static bool s_enabled = true;
		inline static bool s_reportedOff = false;

		b2WorldId m_world = b2_nullWorldId;
		int m_subSteps = 4;
		int m_workersAsked = 0; // SetWorkerCount's value, 0 = automatic
		int m_workers = 0;      // the world's worker count (Box2D's userTaskContext points here)
		float m_stepRate = 60.f;
		float m_maxSpeed = 0.f;       // SetMaximumSpeed's value, 0 = Box2D's
		float m_sleepThreshold = 0.f; // SetDefaultSleepThreshold's value, 0 = Box2D's
		float m_worldUnits = 1.f;     // length units the world was made with
		Signal<float> m_stepSignal;
		long long m_steps = 0;       // world steps taken (Step), for GetStats
		double m_totalStepMs = 0.0;  // sum of their b2Profile::step
		Filter16 m_layers;
	};
}
