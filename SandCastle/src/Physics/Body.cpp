#include "pch.h"
#include "SandCastle/Physics/Body.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/Physics/PhysicsSystem.h"
#include <cstddef>
#include "SandCastle/Core/Math.h"
#include <algorithm>
#include <cmath>

namespace SandCastle
{
	Body::Body(Bitmask16 layer) :
		m_layer(layer),
		m_mask(65535),
		m_bodyId(b2_nullBodyId),
		m_rotation(0),
		m_YisZ(false)
	{

	}
	Body::Body(Body&& body) noexcept
	{
		MoveFrom(std::move(body));
	}

	Body& Body::operator=(Body&& body) noexcept
	{
		if (this != &body)
		{
			DetachColliders();
			if (B2_IS_NON_NULL(m_bodyId) && b2Body_IsValid(m_bodyId))
			{
				b2DestroyBody(m_bodyId);
			}
			//This instance stays where it is: on an entity, it keeps that entity;
			//off the ECS, it takes the other body's (as before)
			const EntityId entity = userData.entityId;
			MoveFrom(std::move(body));
			if (m_onEntity)
				userData.entityId = entity;
		}
		return *this;
	}

	Body::~Body()
	{
		DetachColliders();
		//Free the body in the Box2D world. The id is null if this instance
		//has been moved from, and stale if the world has already been destroyed.
		if (B2_IS_NON_NULL(m_bodyId) && b2Body_IsValid(m_bodyId))
		{
			b2DestroyBody(m_bodyId);
		}
	}

	Body* Body::FromUserData(void* boxUserData)
	{
		if (boxUserData == nullptr)
			return nullptr;
		//The Box2D body's user data is &userData (CreateB2Body, MoveFrom): step
		//back to the Body holding it. Body is polymorphic, so offsetof is only
		//conditionally supported by the standard; MSVC supports it.
#pragma warning(suppress: 4644)
		constexpr size_t offset = offsetof(Body, userData);
		return reinterpret_cast<Body*>(static_cast<char*>(boxUserData) - offset);
	}

	void Body::CreateB2Body(b2BodyType type, Vec2f position, Bitmask16 layer)
	{
		m_layer = layer;
		m_type = type == b2_dynamicBody ? Type::Dynamic : type == b2_kinematicBody ? Type::Kinematic : Type::Static;
		b2BodyDef def = b2DefaultBodyDef();
		def.type = type;
		def.position = position;
		def.userData = &userData;
		//Physics::SetDefaultSleepThreshold (0: Box2D's, which follows the length units)
		if (Physics::Instance()->m_sleepThreshold > 0.f)
			def.sleepThreshold = Physics::Instance()->m_sleepThreshold;
		//Physics off: the body stays empty (null id), like a moved-from one
		b2WorldId world;
		if (!Physics::World(world, "creating a Body"))
			return;
		m_bodyId = b2CreateBody(world, &def);
	}

	void Body::DetachColliders()
	{
		for (auto& collider : m_colliders)
		{
			collider->m_shapes.clear();
			collider->m_body = nullptr;
		}
		m_colliders.clear();
	}

	void Body::MoveFrom(Body&& body) noexcept
	{
		m_layer = body.m_layer;
		m_mask = body.m_mask;
		m_YisZ = body.m_YisZ;
		m_rotation = body.m_rotation;
		m_type = body.m_type;
		m_bodyId = body.m_bodyId;
		m_colliders = std::move(body.m_colliders);
		userData = body.userData;
		body.m_bodyId = b2_nullBodyId;

		//The Box2D body and the colliders still point to the old instance
		if (B2_IS_NON_NULL(m_bodyId))
		{
			b2Body_SetUserData(m_bodyId, &userData);
		}
		for (auto& collider : m_colliders)
		{
			collider->m_body = this;
		}
	}

	void Body::SetLayer(Bitmask16 layer)
	{
		m_layer = layer;
		for (auto& collider : m_colliders)
		{
			collider->SetFilter(GetB2Filter());
		}
	}

	void Body::SetLayerMask(Bitmask16 mask)
	{
		m_mask = mask;
		for (auto& collider : m_colliders)
		{
			collider->SetFilter(GetB2Filter());
		}
	}

	void Body::AddCollider(sptr<Collider> collider)
	{
		if (B2_IS_NULL(m_bodyId) && !Physics::IsEnabled())
		{
			Physics::ReportOff("Body::AddCollider");
			return;
		}
		if (B2_IS_NULL(m_bodyId))
		{
			LOG_ERROR("Cannot add a collider to a Body with no underlying Box2D body. Use StaticBody or KinematicBody.");
			return;
		}
		if (collider == nullptr)
		{
			LOG_ERROR("Body::AddCollider: null collider.");
			return;
		}
		//A collider makes its shapes on one body: a second body would mix both
		//bodies' shapes in it (ClearCollider on either would destroy them all)
		if (collider->GetBody() != nullptr)
		{
			LOG_ERROR(collider->GetBody() == this
				? "Body::AddCollider: this collider is already on this body: ignored."
				: "Body::AddCollider: this collider is already on another body: ignored. Make one collider per body.");
			return;
		}
		//Attach collider and body
		collider->SetBody(this, GetB2Filter());
		m_colliders.emplace_back(collider);
	}

	void Body::ClearCollider()
	{
		for (auto& collider : m_colliders)
		{
			collider->DestroyShapes();
		}
		m_colliders.clear();
		//Shape destruction defers the mass update, recompute once at the end
		if (B2_IS_NON_NULL(m_bodyId) && b2Body_IsValid(m_bodyId))
		{
			b2Body_ApplyMassFromShapes(m_bodyId);
		}
	}

	void Body::OverlappingBodies(std::vector<OverlapResult>& results)
	{
		Physics::BodyOverlap(results, this, m_mask);
	}

	int Body::GetContacts(std::vector<BodyContact>& contacts, ContactFrame frame) const
	{
		contacts.clear();
		if (!b2Body_IsValid(m_bodyId))
			return 0;
		const int capacity = b2Body_GetContactCapacity(m_bodyId);
		if (capacity <= 0)
			return 0;
		//One scratch buffer a thread: it only grows, so no call allocates once it's big enough
		thread_local std::vector<b2ContactData> scratch;
		if (scratch.size() < (size_t)capacity)
			scratch.resize((size_t)capacity);
		const int count = b2Body_GetContactData(m_bodyId, scratch.data(), capacity);
		const b2Transform xf = b2Body_GetTransform(m_bodyId);
		const bool local = frame == ContactFrame::Body;
		for (int i = 0; i < count; i++)
		{
			const b2ContactData& cd = scratch[(size_t)i];
			const b2Manifold& m = cd.manifold;
			if (m.pointCount <= 0)
				continue;
			const b2BodyId bodyA = b2Shape_GetBody(cd.shapeIdA);
			const bool selfIsA = B2_ID_EQUALS(bodyA, m_bodyId);
			BodyContact c;
			c.otherB2Body = selfIsA ? b2Shape_GetBody(cd.shapeIdB) : bodyA;
			void* userData = b2Body_GetUserData(c.otherB2Body);
			c.other = FromUserData(userData);
			if (userData)
				c.entityId = static_cast<Collider::UserData*>(userData)->entityId;
			//Box2D's normal points from shape A to shape B
			b2Vec2 normal = selfIsA ? m.normal : b2Neg(m.normal);
			if (local)
				normal = b2InvRotateVector(xf.q, normal);
			c.normal = Vec2f(normal.x, normal.y);
			c.pointCount = m.pointCount < 2 ? m.pointCount : 2;
			for (int p = 0; p < c.pointCount; p++)
			{
				const b2ManifoldPoint& mp = m.points[p];
				//The world point (the anchors are center-of-mass relative inside Box2D: not used)
				const b2Vec2 point = local ? b2InvTransformPoint(xf, mp.point) : mp.point;
				c.points[p].point = Vec2f(point.x, point.y);
				c.points[p].separation = mp.separation;
				c.points[p].normalImpulse = mp.normalImpulse;
			}
			contacts.push_back(c);
		}
		return (int)contacts.size();
	}

	Body::Type Body::GetType() const
	{
		return m_type;
	}

	void Body::UpdateTransform(Vec3f position, float rotation)
	{
		Teleport(position, rotation);
	}

	b2Vec2 Body::ToB2Position(Vec3f position) const
	{
		return b2Vec2{ position.x, m_YisZ ? position.z : position.y };
	}

	bool Body::Teleport(Vec3f position, float rotation)
	{
		b2Vec2 pos = ToB2Position(position);
		//Teleporting is expensive, skip when the body didn't move
		b2Vec2 current = b2Body_GetPosition(m_bodyId);
		if (current.x == pos.x && current.y == pos.y && m_rotation == rotation)
			return false;

		m_rotation = rotation;
		//Engine rotations are counter-clockwise positive (renderer and
		//Math::AngleToVec agree on this), exactly like Box2D
		b2Body_SetTransform(m_bodyId, pos, b2MakeRot(Math::Radians(rotation)));
		return true;
	}

	void Body::SetYisZ(bool yIsZ)
	{
		m_YisZ = yIsZ;
	}

	Vec2f Body::GetPosition() const
	{
		return b2Body_GetPosition(m_bodyId);
	}

	float Body::GetRotation() const
	{
		return Math::Degrees(b2Rot_GetAngle(b2Body_GetRotation(m_bodyId)));
	}

	Bitmask16 Body::GetLayer() const
	{
		return m_layer;
	}

	Bitmask16 Body::GetLayerMask() const
	{
		return m_mask;
	}

	b2BodyId Body::GetB2Body() const
	{
		return m_bodyId;
	}

	b2Filter Body::GetB2Filter() const
	{
		b2Filter filter = b2DefaultFilter();
		filter.categoryBits = m_layer.flags;
		filter.maskBits = m_mask.flags;
		filter.groupIndex = 0;
		return filter;
	}

	const std::vector<sptr<Collider>>* Body::GetColliders()
	{
		return &m_colliders;
	}

	b2AABB Body::GetAABB()
	{
		return b2Body_ComputeAABB(m_bodyId);
	}

	StaticBody::StaticBody(Vec2f position, Bitmask16 layer) : Body(layer)
	{
		CreateB2Body(b2_staticBody, position, layer);
	}
	StaticBody::StaticBody(StaticBody&& body) noexcept
	{
		MoveFrom(std::move(body));
	}
	KinematicBody::KinematicBody(Bitmask16 layer) : Body(layer)
	{
		CreateB2Body(b2_kinematicBody, Vec2f(0, 0), layer);
	}
	KinematicBody::KinematicBody(KinematicBody&& body) noexcept :
		m_placed(body.m_placed)
	{
		MoveFrom(std::move(body));
	}

	void KinematicBody::StopMoving()
	{
		b2Vec2 velocity = b2Body_GetLinearVelocity(m_bodyId);
		if (velocity.x != 0.f || velocity.y != 0.f)
		{
			b2Body_SetLinearVelocity(m_bodyId, b2Vec2_zero);
		}
		if (b2Body_GetAngularVelocity(m_bodyId) != 0.f)
		{
			b2Body_SetAngularVelocity(m_bodyId, 0.f);
		}
	}

	void KinematicBody::UpdateTransform(Vec3f position, float rotation)
	{
		if (B2_IS_NULL(m_bodyId))
			return;
		Teleport(position, rotation);
		//A jump, not a motion: nothing keeps moving afterwards
		StopMoving();
		m_placed = true;
	}

	void KinematicBody::FollowTransform(Vec3f position, float rotation, float timeStep)
	{
		if (B2_IS_NULL(m_bodyId))
			return;
		//First placement (the body is created at the origin), or a paused
		//world (time scale 0): jump there instead of sweeping across
		if (!m_placed || !(timeStep > 0.f))
		{
			UpdateTransform(position, rotation);
			return;
		}

		//The last step's velocity would carry on: b2Body_SetTargetTransform
		//leaves it as it is when the new one is below the sleep threshold
		StopMoving();

		b2Vec2 target = ToB2Position(position);
		b2Rot targetRot = b2MakeRot(Math::Radians(rotation));
		b2Transform current = b2Body_GetTransform(m_bodyId);

		//Already there (up to float noise from integrating the velocity):
		//stay still, the body can sleep
		float dx = target.x - current.p.x;
		float dy = target.y - current.p.y;
		float scale = std::max(1.f, std::max(std::abs(target.x), std::abs(target.y)));
		float linearSlop = 1e-5f * scale;
		if (dx * dx + dy * dy <= linearSlop * linearSlop
			&& std::abs(b2RelativeAngle(targetRot, current.q)) <= 1e-5f)
			return;

		m_rotation = rotation;
		//Sets the velocity that reaches the target in timeStep and wakes the
		//body: what rests on it is carried (friction) and pushed (contacts)
		b2Body_SetTargetTransform(m_bodyId, b2Transform{ target, targetRot }, timeStep);

		//Too slow to count as motion for Box2D (below the sleep threshold):
		//it stayed still, so place it exactly
		b2Vec2 velocity = b2Body_GetLinearVelocity(m_bodyId);
		if (velocity.x == 0.f && velocity.y == 0.f && b2Body_GetAngularVelocity(m_bodyId) == 0.f)
		{
			b2Body_SetTransform(m_bodyId, target, targetRot);
		}
	}

	DynamicBody::DynamicBody(Vec2f position, Bitmask16 layer) : Body(layer),
		m_prevPosition(position),
		m_currPosition(position)
	{
		CreateB2Body(b2_dynamicBody, position, layer);
	}
	DynamicBody::DynamicBody(DynamicBody&& body) noexcept :
		m_prevPosition(body.m_prevPosition),
		m_currPosition(body.m_currPosition),
		m_prevRotation(body.m_prevRotation),
		m_currRotation(body.m_currRotation)
	{
		//A new instance: its entity (if it goes into the ECS) comes from
		//PhysicsSystem's on_construct hook, not from the other body
		MoveFrom(std::move(body));
	}

	DynamicBody& DynamicBody::operator=(DynamicBody&& body) noexcept
	{
		if (this != &body)
		{
			Body::operator=(std::move(body));
			m_prevPosition = body.m_prevPosition;
			m_currPosition = body.m_currPosition;
			m_prevRotation = body.m_prevRotation;
			m_currRotation = body.m_currRotation;
			//Same entity, new body: drive the Transform from it
			QueueSync();
		}
		return *this;
	}

	DynamicBody::~DynamicBody()
	{
		if (m_syncIndex >= 0 && PhysicsSystem::s_active != nullptr)
		{
			PhysicsSystem::s_active->Unqueue(this);
		}
	}

	void DynamicBody::QueueSync()
	{
		if (PhysicsSystem::s_active != nullptr)
		{
			PhysicsSystem::s_active->Queue(this);
		}
	}

	void DynamicBody::UpdateTransform(Vec3f position, float rotation)
	{
		//Box2D's teleport doesn't wake a sleeping body: it would hang at its
		//new place until something touches it
		if (Teleport(position, rotation))
		{
			b2Body_SetAwake(m_bodyId, true);
		}
		//Teleport: snap the interpolation to the new state instead of gliding there
		m_currPosition = GetPosition();
		m_currRotation = GetRotation();
		m_prevPosition = m_currPosition;
		m_prevRotation = m_currRotation;
		//Write the Transform there on the next frame, even with no step
		QueueSync();
	}

	void DynamicBody::SetVelocity(Vec2f velocity)
	{
		//Setting the velocity of a sleeping body has no effect until it wakes
		b2Body_SetAwake(m_bodyId, true);
		b2Body_SetLinearVelocity(m_bodyId, velocity);
	}

	Vec2f DynamicBody::GetVelocity() const
	{
		return b2Body_GetLinearVelocity(m_bodyId);
	}

	void DynamicBody::SetAngularVelocity(float degreesPerSecond)
	{
		b2Body_SetAwake(m_bodyId, true);
		b2Body_SetAngularVelocity(m_bodyId, Math::Radians(degreesPerSecond));
	}

	float DynamicBody::GetAngularVelocity() const
	{
		return Math::Degrees(b2Body_GetAngularVelocity(m_bodyId));
	}

	void DynamicBody::ApplyForce(Vec2f force)
	{
		b2Body_ApplyForceToCenter(m_bodyId, force, true);
	}

	void DynamicBody::ApplyImpulse(Vec2f impulse)
	{
		b2Body_ApplyLinearImpulseToCenter(m_bodyId, impulse, true);
	}

	void DynamicBody::SetGravityScale(float scale)
	{
		b2Body_SetAwake(m_bodyId, true);
		b2Body_SetGravityScale(m_bodyId, scale);
	}

	float DynamicBody::GetGravityScale() const
	{
		return b2Body_GetGravityScale(m_bodyId);
	}

	void DynamicBody::SetFixedRotation(bool fixed)
	{
		b2Body_SetFixedRotation(m_bodyId, fixed);
	}

	void DynamicBody::SetLinearDamping(float damping)
	{
		b2Body_SetLinearDamping(m_bodyId, damping);
	}

	void DynamicBody::SetAngularDamping(float damping)
	{
		b2Body_SetAngularDamping(m_bodyId, damping);
	}

	float DynamicBody::GetMass() const
	{
		return b2Body_GetMass(m_bodyId);
	}

	float DynamicBody::GetRotationalInertia() const
	{
		if (B2_IS_NULL(m_bodyId))
			return 0.f;
		return b2Body_GetRotationalInertia(m_bodyId);
	}

	Vec2f DynamicBody::GetWorldCenterOfMass() const
	{
		if (B2_IS_NULL(m_bodyId))
			return Vec2f(0, 0);
		return b2Body_GetWorldCenterOfMass(m_bodyId);
	}

	Vec2f DynamicBody::GetLocalCenterOfMass() const
	{
		if (B2_IS_NULL(m_bodyId))
			return Vec2f(0, 0);
		return b2Body_GetLocalCenterOfMass(m_bodyId);
	}

	void DynamicBody::ApplyAngularImpulse(float impulse)
	{
		if (B2_IS_NULL(m_bodyId))
			return;
		b2Body_ApplyAngularImpulse(m_bodyId, impulse, true);
	}

	void DynamicBody::ApplyImpulseAt(Vec2f impulse, Vec2f worldPoint)
	{
		if (B2_IS_NULL(m_bodyId))
			return;
		b2Body_ApplyLinearImpulse(m_bodyId, impulse, worldPoint, true);
	}

	void DynamicBody::SetSleepThreshold(float unitsPerSecond)
	{
		if (B2_IS_NULL(m_bodyId))
			return;
		if (!(unitsPerSecond >= 0.f) || !std::isfinite(unitsPerSecond))
		{
			LOG_WARN("DynamicBody::SetSleepThreshold({0}): must be 0 or more, ignored.", unitsPerSecond);
			return;
		}
		b2Body_SetSleepThreshold(m_bodyId, unitsPerSecond);
	}

	float DynamicBody::GetSleepThreshold() const
	{
		if (B2_IS_NULL(m_bodyId))
			return 0.f;
		return b2Body_GetSleepThreshold(m_bodyId);
	}

	void DynamicBody::SetAwake(bool awake)
	{
		if (B2_IS_NULL(m_bodyId))
			return;
		//Asleep: no move events, so PhysicsSystem writes its last state and
		//drops it from the sync list on its own
		b2Body_SetAwake(m_bodyId, awake);
	}

	bool DynamicBody::IsAwake() const
	{
		if (B2_IS_NULL(m_bodyId))
			return false;
		return b2Body_IsAwake(m_bodyId);
	}

	Vec2f DynamicBody::GetPointVelocity(Vec2f worldPoint) const
	{
		if (B2_IS_NULL(m_bodyId))
			return Vec2f(0, 0);
		return b2Body_GetWorldPointVelocity(m_bodyId, worldPoint);
	}
}
