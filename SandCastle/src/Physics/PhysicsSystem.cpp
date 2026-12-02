#include "pch.h"
#include "SandCastle/Physics/PhysicsSystem.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/Physics/Body.h"
#include "SandCastle/Render/Transform.h"
#include "SandCastle/ECS/Entity.h"
#include "SandCastle/ECS/Systems.h"

namespace SandCastle
{
	PhysicsSystem::PhysicsSystem()
	{
		SetPriority(99999);
	}
	void PhysicsSystem::Start()
	{
	}
	//Shortest-path angle interpolation, in degrees
	static float LerpAngle(float from, float to, float t)
	{
		float delta = to - from;
		while (delta > 180.f) delta -= 360.f;
		while (delta < -180.f) delta += 360.f;
		return from + delta * t;
	}

	void PhysicsSystem::Update()
	{
		//Physics has its own step rate, apart from Systems' fixed step. Real
		//(unscaled) time accumulates; each step simulates stepTime * timeScale,
		//as Systems does with FixedDelta.
		float stepTime = Physics::GetStepTime();
		float frameTime = (float)Time::UnscaledDelta();
		m_accumulator += frameTime;
		//Count the frame's steps first: kinematic bodies spread their motion
		//over all of them
		int steps = 0;
		while (m_accumulator >= stepTime)
		{
			m_accumulator -= stepTime;
			if (++steps >= m_maxStepsPerFrame)
			{
				//Steps cost more than the frame can hold: drop the rest of the
				//time (the simulation runs in slow motion) rather than spiral.
				if (m_accumulator >= stepTime)
				{
					//A single long frame (loading, a breakpoint, a window drag) isn't
					//slow physics: drop it quietly.
					if (!m_warnedDrop && frameTime < 0.25f)
					{
						m_warnedDrop = true;
						LOG_WARN("PhysicsSystem: more than {0} physics steps in a frame ({1} Hz): time dropped, physics runs slower than real time. Warned once.",
							m_maxStepsPerFrame, Physics::GetStepRate());
					}
					m_accumulator = 0.f;
				}
				break;
			}
		}
		for (int i = 0; i < steps; i++)
		{
			Step(stepTime * Time::GetTimeScale(), steps - i);
		}

		//Dynamic bodies drive their entity's transform. The simulation moves
		//one physics step at a time; render frames in between interpolate
		//between the last two steps so motion stays smooth at any framerate,
		//at the cost of up to one physics step of visual latency.
		float alpha = m_accumulator / stepTime;
		if (alpha > 1.f)
			alpha = 1.f;
		Entity::View<DynamicBody, Transform>().each([alpha](DynamicBody& body, Transform& transform)
			{
				//Resting/sleeping bodies have prev == curr: the lerp collapses to
				//the exact rest state, so writing unconditionally is both cheap
				//and guarantees the transform lands on the final position.
				Vec2f position = Vec::Lerp(body.m_prevPosition, body.m_currPosition, alpha);
				float rotation = LerpAngle(body.m_prevRotation, body.m_currRotation, alpha);

				//Box2D works in world space, so the result has to go back in as
				//world space. Writing it straight to the local slot would place a
				//parented body at its parent's offset twice over.
				Vec3f world = transform.GetPosition();
				if (body.m_YisZ)
				{
					transform.SetWorldPosition(position.x, world.y, position.y);
				}
				else
				{
					transform.SetWorldPosition(position.x, position.y, world.z);
				}
				transform.SetWorldRotation(rotation);
			});
	}
	void PhysicsSystem::Step(float deltaTime, int remainingSteps)
	{
		//Kinematic bodies follow their entity's transform with a velocity (not
		//a teleport), so they carry and push what they touch. The Transform
		//only changes between frames: each step covers an equal share of what
		//is left of the way, and the last step of the frame reaches it.
		float followTime = deltaTime * remainingSteps;
		Entity::View<KinematicBody, Transform>().each([followTime](KinematicBody& body, Transform& transform)
			{
				//One walk up the parent chain instead of one per value
				auto world = transform.GetWorld();
				body.FollowTransform(world.position, world.rotation, followTime);
			});

		Physics::Step(deltaTime);

		//Snapshot the simulated state; Update() interpolates between the last two snapshots
		Entity::View<DynamicBody>().each([](DynamicBody& body)
			{
				body.m_prevPosition = body.m_currPosition;
				body.m_prevRotation = body.m_currRotation;
				//A sleeping body didn't move
				if (b2Body_IsAwake(body.GetB2Body()))
				{
					body.m_currPosition = body.GetPosition();
					body.m_currRotation = body.GetRotation();
					//Keep the teleport-skip cache honest in case UpdateTransform is ever called
					body.m_rotation = body.m_currRotation;
				}
			});
	}
	int PhysicsSystem::GetUsedMethod()
	{
		return System::Method::Updt;
	}

}
