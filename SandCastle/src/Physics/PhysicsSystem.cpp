#include "pch.h"
#include "SandCastle/Physics/PhysicsSystem.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/Physics/Body.h"
#include "SandCastle/Render/Transform.h"
#include "SandCastle/ECS/Entity.h"
#include "SandCastle/ECS/Systems.h"
#include "SandCastle/Core/Math.h"

namespace SandCastle
{
	PhysicsSystem* PhysicsSystem::s_active = nullptr;

	PhysicsSystem::PhysicsSystem()
	{
		SetPriority(99999);
		if (s_active != nullptr)
		{
			LOG_ERROR("PhysicsSystem: a second PhysicsSystem was created; only the last one syncs DynamicBodies");
			s_active->m_moving.clear();
			Entity::registry.on_construct<DynamicBody>().disconnect<&PhysicsSystem::OnBodyAdded>(*s_active);
		}
		s_active = this;
		//Bodies added from now on announce themselves; those already there
		//(made in the game's Init, before Engine::Init pushes this system)
		//are found now. Each is synced once, then only when it moves.
		Entity::registry.on_construct<DynamicBody>().connect<&PhysicsSystem::OnBodyAdded>(*this);
		Entity::registry.view<DynamicBody>().each([this](EntityId entity, DynamicBody& body)
			{
				body.m_entity = entity;
				body.m_syncIndex = -1;
				Queue(&body);
			});
	}
	PhysicsSystem::~PhysicsSystem()
	{
		if (s_active != this)
			return;
		Entity::registry.on_construct<DynamicBody>().disconnect<&PhysicsSystem::OnBodyAdded>(*this);
		for (DynamicBody* body : m_moving)
		{
			body->m_syncIndex = -1;
		}
		m_moving.clear();
		s_active = nullptr;
	}
	void PhysicsSystem::OnBodyAdded(entt::registry& registry, EntityId entity)
	{
		DynamicBody& body = registry.get<DynamicBody>(entity);
		body.m_entity = entity;
		//Snap the Transform to the new body on the next frame
		Queue(&body);
	}
	void PhysicsSystem::Queue(DynamicBody* body)
	{
		if (body->m_syncIndex >= 0 || body->m_entity == entt::null)
			return;
		body->m_syncIndex = (int)m_moving.size();
		m_moving.push_back(body);
	}
	void PhysicsSystem::Unqueue(DynamicBody* body)
	{
		int index = body->m_syncIndex;
		if (index < 0)
			return;
		DynamicBody* last = m_moving.back();
		m_moving[(size_t)index] = last;
		last->m_syncIndex = index;
		m_moving.pop_back();
		body->m_syncIndex = -1;
	}
	size_t PhysicsSystem::GetSyncedCount() const
	{
		return m_syncedCount;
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
		Advance((float)Time::UnscaledDelta());
	}
	void PhysicsSystem::Advance(float frameTime)
	{
		//Physics has its own step rate, apart from Systems' fixed step. Real
		//(unscaled) time accumulates; each step simulates stepTime * timeScale,
		//as Systems does with FixedDelta.
		float stepTime = Physics::GetStepTime();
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
		SyncTransforms(alpha);
	}
	void PhysicsSystem::SyncTransforms(float alpha)
	{
		m_syncedCount = m_moving.size();
		//Backwards: Unqueue moves the last body into the slot just written
		for (size_t i = m_moving.size(); i-- > 0;)
		{
			DynamicBody& body = *m_moving[i];
			Transform* transform = Entity::registry.try_get<Transform>(body.m_entity);
			if (transform != nullptr)
			{
				Vec2f position = Vec::Lerp(body.m_prevPosition, body.m_currPosition, alpha);
				float rotation = LerpAngle(body.m_prevRotation, body.m_currRotation, alpha);

				//Box2D works in world space, so the result has to go back in as
				//world space. Writing it straight to the local slot would place a
				//parented body at its parent's offset twice over.
				Vec3f world = transform->GetPosition();
				if (body.m_YisZ)
				{
					transform->SetWorldPosition(position.x, world.y, position.y);
				}
				else
				{
					transform->SetWorldPosition(position.x, position.y, world.z);
				}
				transform->SetWorldRotation(rotation);
			}
			//prev == curr: the body didn't move in the last step (asleep, or
			//just added or teleported). This write put it at its exact rest
			//state; it costs nothing more until a step moves it again.
			if (body.m_prevPosition.x == body.m_currPosition.x && body.m_prevPosition.y == body.m_currPosition.y
				&& body.m_prevRotation == body.m_currRotation)
			{
				Unqueue(&body);
			}
		}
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

		//Snapshot the simulated state; Update() interpolates between the last
		//two snapshots. The bodies that moved last step start this one where
		//that one left them; then Box2D lists the bodies this step moved (the
		//awake ones): sleeping bodies are never touched.
		for (DynamicBody* body : m_moving)
		{
			body->m_prevPosition = body->m_currPosition;
			body->m_prevRotation = body->m_currRotation;
		}
		b2WorldId world = Physics::GetB2World();
		if (!b2World_IsValid(world))
			return;
		b2BodyEvents events = b2World_GetBodyEvents(world);
		for (int i = 0; i < events.moveCount; i++)
		{
			const b2BodyMoveEvent& event = events.moveEvents[i];
			//A step listener may have destroyed the body since (its userData is gone)
			if (!b2Body_IsValid(event.bodyId))
				continue;
			Body* moved = Body::FromUserData(event.userData);
			if (moved == nullptr || moved->m_type != Body::Type::Dynamic)
				continue;
			DynamicBody& body = *static_cast<DynamicBody*>(moved);
			//Not in the ECS (a body held by hand): no Transform to drive
			if (body.m_entity == entt::null)
				continue;
			if (body.m_syncIndex < 0)
			{
				//Was at rest: start the step from there
				body.m_prevPosition = body.m_currPosition;
				body.m_prevRotation = body.m_currRotation;
				Queue(&body);
			}
			body.m_currPosition = event.transform.p;
			body.m_currRotation = Math::Degrees(b2Rot_GetAngle(event.transform.q));
			//Keep the teleport-skip cache honest in case UpdateTransform is ever called
			body.m_rotation = body.m_currRotation;
		}
	}
	int PhysicsSystem::GetUsedMethod()
	{
		return System::Method::Updt;
	}

}
