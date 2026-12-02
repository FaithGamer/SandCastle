#pragma once
#include "SandCastle/ECS/System.h"
#include "SandCastle/ECS/EntityId.h"
#include <vector>

namespace SandCastle
{
	class DynamicBody;

	/// @brief Engine system, pushed by Engine::Init unless EngineSettings::physics is false.
	/// Each frame (Update): steps the Box2D world at Physics::GetStepRate() (its own
	/// accumulator, apart from Systems' fixed step; at most 4 steps a frame, then the
	/// rest of the time is dropped with one warning). Before each step, every
	/// KinematicBody gets the velocity that brings it to the Transform on the same
	/// entity by the frame's last step (KinematicBody::FollowTransform). After each
	/// step, only the DynamicBodies that moved are snapshotted (Box2D's body move
	/// events: sleeping bodies cost nothing). Then it writes their state to their
	/// Transform, interpolated between the last two steps (smooth visuals at any
	/// framerate, up to one physics step of latency). A body that stops moving gets
	/// one last write at its rest state; a DynamicBody added to an entity, or
	/// teleported with UpdateTransform, gets one write right away.
	/// Priority 99999: it runs before the game's systems in Update.
	class PhysicsSystem : public System
	{
	public:
		PhysicsSystem();
		~PhysicsSystem() override;
		void Start() override;
		void Update() override;
		int GetUsedMethod() override;

		/// @brief What Update does, with the frame's time given instead of read from Time::UnscaledDelta:
		/// the steps it holds (each one: kinematic follow, Physics::Step, snapshot of the moved bodies),
		/// then the Transform writes. For tests and headless code.
		/// @param frameTime Unscaled seconds since the last frame.
		void Advance(float frameTime);
		/// @brief How many DynamicBodies the last frame wrote to their Transform: the moving ones, plus
		/// those that just stopped, were added or were teleported. Sleeping bodies aren't counted.
		size_t GetSyncedCount() const;

	private:
		friend class DynamicBody;
		/// @brief One physics step. remainingSteps counts this one and the frame's steps after it.
		void Step(float deltaTime, int remainingSteps);
		/// @brief Write the moving bodies' Transforms, interpolated at alpha; drop the ones at rest.
		void SyncTransforms(float alpha);
		/// @brief EnTT on_construct<DynamicBody>: learn the body's entity, sync it once.
		void OnBodyAdded(entt::registry& registry, EntityId entity);
		/// @brief Add to the list of bodies to write (no-op when already in it or not in the ECS).
		void Queue(DynamicBody* body);
		/// @brief Remove from that list (swap with the last).
		void Unqueue(DynamicBody* body);

		float m_accumulator = 0.f;
		int m_maxStepsPerFrame = 4;
		bool m_warnedDrop = false;
		/// DynamicBodies whose Transform is written each frame: moved in the last step, or waiting for
		/// one last write. Pointers are stable (Body is a PointableComponent); ~DynamicBody unqueues.
		std::vector<DynamicBody*> m_moving;
		size_t m_syncedCount = 0;
		/// The live PhysicsSystem, for DynamicBody (teleports, destruction). One at a time.
		static PhysicsSystem* s_active;
	};
}
