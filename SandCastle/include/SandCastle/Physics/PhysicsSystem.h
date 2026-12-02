#pragma once
#include "SandCastle/ECS/System.h"

namespace SandCastle
{
	/// @brief Engine system, pushed by Engine::Init unless EngineSettings::physics is false.
	/// Each frame (Update): steps the Box2D world at Physics::GetStepRate() (its own
	/// accumulator, apart from Systems' fixed step; at most 4 steps a frame, then the
	/// rest of the time is dropped with one warning). Before each step, every
	/// KinematicBody gets the velocity that brings it to the Transform on the same
	/// entity by the frame's last step (KinematicBody::FollowTransform); after each
	/// step, every DynamicBody is snapshotted. Then it writes every DynamicBody's
	/// state to its Transform,
	/// interpolated between the last two steps (smooth visuals at any framerate,
	/// up to one physics step of latency).
	/// Priority 99999: it runs before the game's systems in Update.
	class PhysicsSystem : public System
	{
	public:
		PhysicsSystem();
		void Start() override;
		void Update() override;
		int GetUsedMethod() override;

	private:
		/// @brief One physics step. remainingSteps counts this one and the frame's steps after it.
		void Step(float deltaTime, int remainingSteps);

		float m_accumulator = 0.f;
		int m_maxStepsPerFrame = 4;
		bool m_warnedDrop = false;
	};
}
