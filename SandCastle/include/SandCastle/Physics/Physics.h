#pragma once

#include "SandCastle/Internal/Singleton.h"
#include "SandCastle/Core/Bitmask.h"
#include "SandCastle/Core/Signal.h"
#include "SandCastle/Physics/Body.h"

namespace SandCastle
{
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
	/// layers) still work.
	class Physics : public Singleton<Physics>
	{
	public:
		Physics();
		~Physics();

		static void RaycastClosest(RaycastResult& result, Vec2f start, Vec2f end, Bitmask16 mask = 65535);
		static void RaycastAll(std::vector<RaycastResult>& results, Vec2f start, Vec2f end, Bitmask16 mask = 65535);
		static void CircleOverlap(std::vector<OverlapResult>& results, Vec2f pos, float radius, Bitmask16 mask = 65535);
		static void PointInside(std::vector<OverlapResult>& results, Vec2f pos, Bitmask16 mask = 65535);
		static void BodyOverlap(std::vector<OverlapResult>& results, Body* body, Bitmask16 mask = 65535);
		static int GetBodyCount();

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
		/// (b2World_GetContactEvents, b2World_GetProfile, ...) are only valid until
		/// the next step: read them here. Forces applied between two steps add up
		/// until the next one; per-step forces go here too.
		/// Not sent while physics is off.
		static Signal<float>* GetStepSignal();
		/// @brief False when the game turned physics off (EngineSettings::physics = false).
		static bool IsEnabled();
		/// @brief World gravity in units per second squared, applied to DynamicBody instances. Default {0, -9.81}.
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

		/// @brief Enable/Disable drawing the colliders wireframe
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

		inline static bool s_enabled = true;
		inline static bool s_reportedOff = false;

		b2WorldId m_world = b2_nullWorldId;
		int m_subSteps = 4;
		int m_workersAsked = 0; // SetWorkerCount's value, 0 = automatic
		int m_workers = 0;      // the world's worker count (Box2D's userTaskContext points here)
		float m_stepRate = 60.f;
		Signal<float> m_stepSignal;
		Filter16 m_layers;
	};
}
