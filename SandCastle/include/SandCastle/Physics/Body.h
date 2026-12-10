#pragma once

#include "box2d/box2d.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Physics/Collider.h"
#include "SandCastle/Core/Bitmask.h"
#include "SandCastle/ECS/EntityId.h"
#include "SandCastle/ECS/Components.h"
#include "SandCastle/Core/std_macros.h"

namespace SandCastle
{
	class PhysicsSystem;

	/// @brief Output of Physics::RaycastClosest / RaycastAll. `hit` indicates whether the ray hit anything; the bool conversion lets `if (result)` work directly.
	struct RaycastResult
	{
		EntityId entityId = EntityId(0);
		Vec2f point = 0;
		Vec2f normal = 0;
		float distance = 0;
		bool hit = false;
		Bitmask16 layer;

		operator bool()
		{
			return hit;
		}
	};

	/// @brief Output of overlap queries (CircleOverlap, BodyOverlap, PointInside): identifies the entity, optional distance, and the layer it sits on.
	struct OverlapResult
	{
		EntityId entityId;
		float distance;
		Bitmask16 layer;
	};

	/// @brief Which frame Body::GetContacts gives points and normals in.
	enum class ContactFrame
	{
		/// World units, in Box2D's plane like Body::GetPosition (x and z with SetYisZ).
		World,
		/// The body's own frame: relative to its origin (GetPosition), unrotated by its rotation.
		Body
	};

	/// @brief One point of a BodyContact.
	struct ContactPoint
	{
		/// @brief Where the shapes touch, in the frame asked for.
		Vec2f point = 0;
		/// @brief Distance between the shapes at the point: negative when they overlap. Box2D keeps speculative
		/// points a little apart (positive) too.
		float separation = 0;
		/// @brief Impulse the last step pushed the shapes apart with along the normal (0: touching, not pressing).
		float normalImpulse = 0;
	};

	struct Body;

	/// @brief A touching contact between a body and another, from Body::GetContacts: one per pair of touching
	/// shapes, so a compound body (several colliders, or a Polygon2D's pieces) can touch one neighbour several times.
	struct BodyContact
	{
		/// @brief The other body's entity, like the query results (EntityId(0) when it isn't on one).
		EntityId entityId = EntityId(0);
		/// @brief The other body, or nullptr when it isn't a SandCastle Body.
		Body* other = nullptr;
		/// @brief The other body's Box2D id.
		b2BodyId otherB2Body = b2_nullBodyId;
		/// @brief Unit normal pointing from this body to the other, in the frame asked for.
		Vec2f normal = 0;
		/// @brief 1 or 2 points, in points[0..pointCount).
		int pointCount = 0;
		ContactPoint points[2];

		/// @brief The smallest separation of the points (the deepest overlap when negative).
		float MinSeparation() const
		{
			float s = points[0].separation;
			for (int i = 1; i < pointCount; i++)
				s = points[i].separation < s ? points[i].separation : s;
			return s;
		}
		/// @brief True when a point overlaps (separation < 0) or was pushed apart in the last step.
		bool Pressed() const
		{
			for (int i = 0; i < pointCount; i++)
				if (points[i].separation < 0.f || points[i].normalImpulse > 0.f)
					return true;
			return false;
		}
	};

	/// @brief Wrapper around a Box2D body. Add colliders (Box2D, Circle2D, Hull2D, Polygon2D) to it; with offsets or
	/// several hulls they make a compound body.
	/// Use the StaticBody / KinematicBody / DynamicBody subclasses to actually create one:
	/// - StaticBody sits at a fixed position.
	/// - KinematicBody follows the entity's Transform with a real velocity (synced by PhysicsSystem each physics step).
	/// - DynamicBody is simulated by Box2D and drives the entity's Transform.
	/// Set the collision layer/mask any time; live shapes are updated.
	struct Body
	{
	public:
		/// The Box2D side keeps a pointer to `userData`, addresses must be stable.
		PointableComponent;

		/// @brief Matches Box2D body types. Each has a dedicated subclass.
		enum class Type
		{
			Static, Kinematic, Dynamic
		};

		Body(Bitmask16 layer = 1);
		Body(Body&& body) noexcept;
		Body& operator=(Body&& body) noexcept;
		virtual ~Body();
		/// @brief Set the layers it's on, shapes already created are updated.
		/// @param layer
		void SetLayer(Bitmask16 layer);
		/// @brief Set the layers it collide with, shapes already created are updated.
		/// @param mask
		void SetLayerMask(Bitmask16 mask);
		/// @brief Add a collider.
		/// Warning: collider geometry cannot be changed after being added. Make sure it's properly initialized
		/// (i.e : Polygon2D SetPoints before adding )
		/// A collider goes on one body only: one already on a body (this one or another) is refused
		/// with an error. Make one collider per body.
		/// @param collider
		void AddCollider(sptr<Collider> collider);
		/// @brief Remove all the colliders from the body.
		/// A DynamicBody left without colliders has mass 0, and Box2D doesn't move a body of mass 0
		/// (no gravity, no forces): it hangs where it is. Add a collider again, or destroy the entity.
		void ClearCollider();

		/// @brief Get the list of overlapping bodies within the appropriate collision layer
		/// @param results
		void OverlappingBodies(std::vector<OverlapResult>& results);
		/// @brief Fill `contacts` with the contacts this body touches as of the last physics step
		/// (b2Body_GetContactData): the other body and its entity, the normal (from this body to the other)
		/// and 1 or 2 points, in world units or in the body's frame. `contacts` is cleared first and its
		/// capacity kept: reuse one vector and no call allocates once it's big enough. A sleeping body keeps
		/// the contacts it fell asleep with. Main thread or jobs (not during Physics::Step).
		/// @param contacts Cleared, then one entry a pair of touching shapes.
		/// @param frame World (default) or Body: points relative to the body's origin, normal unrotated.
		/// @return The number of contacts.
		int GetContacts(std::vector<BodyContact>& contacts, ContactFrame frame = ContactFrame::World) const;
		/// @brief Static, Kinematic or Dynamic.
		Type GetType() const;
		/// @brief Teleport the body. Rotation in degrees, counter-clockwise positive (matches the renderer).
		/// Calling b2Body_SetTransform on GetB2Body() instead bypasses what the subclasses do here
		/// (waking a DynamicBody, resetting its interpolation): use this.
		virtual void UpdateTransform(Vec3f position, float rotation);
		/// @brief Set true for collision to happen in the X/Z plane
		/// @param yIsZ
		void SetYisZ(bool yIsZ);

		/// @brief World position of the body, straight from Box2D.
		Vec2f GetPosition() const;
		/// @brief World rotation of the body in degrees, counter-clockwise positive.
		float GetRotation() const;
		/// @brief Bits identifying which layer(s) this body occupies.
		Bitmask16 GetLayer() const;
		/// @brief Bits identifying which layers this body collides against.
		Bitmask16 GetLayerMask() const;
		/// @brief Underlying Box2D body id (advanced usage: forces, joints, etc.).
		b2BodyId GetB2Body() const;
		/// @brief All colliders attached to this body.
		const std::vector<sptr<Collider>>* GetColliders();
		/// @brief Combined AABB of every collider on this body.
		b2AABB GetAABB();

	public:
		/// @brief The entity owning this body, reported by Box2D queries. Set automatically when the
		/// body is added to an entity (Entity::Add / AddGet of StaticBody, KinematicBody or DynamicBody);
		/// writing it by hand still works. A body outside the ECS reports EntityId(0).
		/// Move assignment keeps this body's entity when it is on one (else it takes the other's).
		Collider::UserData userData;

		/// @brief For internal use: the Body whose `userData` this is (the Box2D body's user data), or nullptr.
		static Body* FromUserData(void* boxUserData);

	protected:

		friend PhysicsSystem;
		friend class Physics;
		b2Filter GetB2Filter() const;
		/// @brief Create the underlying Box2D body, bound to this instance. Called by subclasses.
		void CreateB2Body(b2BodyType type, Vec2f position, Bitmask16 layer);
		/// @brief Steal the Box2D body of another instance (move construction).
		void MoveFrom(Body&& body) noexcept;
		/// @brief Unbind every collider (their shapes die with the Box2D body).
		void DetachColliders();
		/// @brief Box2D position of an engine position (z is the vertical axis when YisZ).
		b2Vec2 ToB2Position(Vec3f position) const;
		/// @brief b2Body_SetTransform, skipped when nothing changed. Returns true when the body moved.
		bool Teleport(Vec3f position, float rotation);

		std::vector<sptr<Collider>> m_colliders;
		Bitmask16 m_layer;
		Bitmask16 m_mask;
		b2BodyId m_bodyId;
		/// Set by CreateB2Body: PhysicsSystem tells DynamicBodies apart in Box2D's move events
		Type m_type = Type::Static;
		/// Last rotation set through UpdateTransform, in degrees. Avoids
		/// redundant (expensive) Box2D teleports when nothing moved.
		float m_rotation;

		bool m_YisZ;
		/// Set when the body is added to an entity (Physics's on_construct hooks): its entity is its own
		bool m_onEntity = false;
	};
	/// @brief Will not move with the transform
	class StaticBody : public Body
	{
	public:
		StaticBody(Vec2f position, Bitmask16 layer = 1);
		StaticBody(StaticBody&& body) noexcept;
		StaticBody& operator=(StaticBody&& body) noexcept = default;
	};
	/// @brief Follows the Transform on the same entity: before each physics step, PhysicsSystem gives it
	/// the velocity that reaches the Transform by the end of the frame's steps (b2Body_SetTargetTransform),
	/// so what rests on it is carried by friction, what it hits is pushed, and sleeping bodies it leaves
	/// wake. Moving it is moving its Transform. Queries between steps see it where the last step left it.
	/// The first sync, and syncs while the time scale is 0, place it without motion (a teleport).
	class KinematicBody : public Body
	{
	public:
		KinematicBody(Bitmask16 layer = 1);
		KinematicBody(KinematicBody&& body) noexcept;
		KinematicBody& operator=(KinematicBody&& body) noexcept = default;

		/// @brief Teleport the body and stop it: a jump, carrying nothing. Set the Transform to the same
		/// place too, or the next physics step sweeps it back to the Transform.
		void UpdateTransform(Vec3f position, float rotation) override;
		/// @brief Set the velocity that brings the body to this position and rotation (degrees, CCW) in
		/// timeStep seconds, and wake it. Teleports instead on the first call and when timeStep <= 0.
		/// Called by PhysicsSystem before each physics step; headless code that steps Physics itself
		/// calls it before Physics::Step.
		/// @param timeStep Seconds to reach the target: the step's time for one step.
		void FollowTransform(Vec3f position, float rotation, float timeStep);

	private:
		void StopMoving();
		/// False until placed once: the first sync teleports from the origin
		bool m_placed = false;
	};
	/// @brief Fully simulated by Box2D: gravity, forces, impulses, collision response.
	/// The PhysicsSystem steps the world on the fixed timestep and writes the simulated
	/// state back to the entity's Transform, interpolated between the last two fixed
	/// steps so visuals stay smooth at any framerate (at the cost of up to one fixed
	/// step of latency). Don't parent the transform and don't move it manually: the
	/// simulation owns it (only moving bodies are written: a sleeping body's Transform moved by hand stays
	/// wrong until the body moves). Teleport it with UpdateTransform: that wakes it, so a sleeping body moved by
	/// code falls from its new place, and its Transform is written on the next frame.
	/// Mass comes from the colliders (density 1). Colliders default friction: 0.6, restitution: 0.
	class DynamicBody : public Body
	{
	public:
		DynamicBody(Vec2f position, Bitmask16 layer = 1);
		DynamicBody(DynamicBody&& body) noexcept;
		/// @brief Takes the other body's Box2D body and state; this one keeps its entity, and its
		/// Transform is written on the next frame.
		DynamicBody& operator=(DynamicBody&& body) noexcept;
		~DynamicBody() override;

		/// @brief Teleport the body, wake it (if it moved) and reset the visual interpolation to the new
		/// state (no glide from the old position). Velocity is kept.
		void UpdateTransform(Vec3f position, float rotation) override;
		/// @brief Set the linear velocity, in world units per second. Wakes the body.
		void SetVelocity(Vec2f velocity);
		Vec2f GetVelocity() const;
		/// @brief Set the angular velocity, in degrees per second, counter-clockwise positive. Wakes the body.
		void SetAngularVelocity(float degreesPerSecond);
		float GetAngularVelocity() const;
		/// @brief Apply a force at the center of mass, accumulated until the next step. Wakes the body.
		void ApplyForce(Vec2f force);
		/// @brief Apply an instant impulse at the center of mass (velocity change = impulse / mass). Wakes the body.
		void ApplyImpulse(Vec2f impulse);
		/// @brief Per-body gravity multiplier: 0 floats, 1 default, negative rises. Wakes the body.
		void SetGravityScale(float scale);
		float GetGravityScale() const;
		/// @brief Prevent the simulation from rotating this body.
		void SetFixedRotation(bool fixed);
		/// @brief Velocity decay per second (0 = none). Acts like drag.
		void SetLinearDamping(float damping);
		/// @brief Angular velocity decay per second (0 = none).
		void SetAngularDamping(float damping);
		/// @brief Mass computed from the colliders.
		float GetMass() const;
		/// @brief Rotational inertia about the center of mass (b2Body_GetRotationalInertia), in
		/// mass * world units^2, from the colliders (density 1). Angular velocity change in radians/s =
		/// angular impulse / inertia. 0 for a body without colliders or with SetFixedRotation.
		float GetRotationalInertia() const;
		/// @brief Center of mass in world units, in Box2D's plane like GetPosition (b2Body_GetWorldCenterOfMass).
		Vec2f GetWorldCenterOfMass() const;
		/// @brief Center of mass relative to the body's origin, unrotated (b2Body_GetLocalCenterOfMass).
		Vec2f GetLocalCenterOfMass() const;
		/// @brief Apply an instant angular impulse (b2Body_ApplyAngularImpulse), in mass * units^2 / s,
		/// counter-clockwise positive: angular velocity changes by impulse / GetRotationalInertia()
		/// radians per second (GetAngularVelocity reads degrees). Wakes the body.
		void ApplyAngularImpulse(float impulse);
		/// @brief Apply an instant impulse at a world point (b2Body_ApplyLinearImpulse), in mass * units / s:
		/// changes the velocity by impulse / mass and, off the center of mass, the spin too. The point
		/// is in world units, in Box2D's plane like GetPosition. Wakes the body.
		void ApplyImpulseAt(Vec2f impulse, Vec2f worldPoint);
		/// @brief Sleep threshold in units per second (b2Body_SetSleepThreshold): slower than this for
		/// half a second, the body may sleep, with the rest of its island (a pile of touching bodies
		/// sleeps whole or not at all). Default Physics::GetDefaultSleepThreshold(): Box2D's
		/// 0.05 m/s in the world's units (1.6 at 32 units a meter). A higher one lets deep piles
		/// settle; 0 keeps the body from sleeping only while it moves at all.
		void SetSleepThreshold(float unitsPerSecond);
		float GetSleepThreshold() const;
		/// @brief Wake the body (true) or put it to sleep (false), now (b2Body_SetAwake). A sleeping
		/// body isn't simulated until something wakes it: a touch, a force, SetVelocity, a teleport.
		/// Box2D sleeps and wakes a whole island: false puts every body touching this one to sleep
		/// too, and true wakes them. Its Transform stays where the last step left it.
		void SetAwake(bool awake);
		/// @brief True while the body is simulated, false asleep.
		bool IsAwake() const;
		/// @brief Velocity of a point fixed to the body, in units per second
		/// (b2Body_GetWorldPointVelocity): the body's velocity plus its spin's at that point.
		/// The point is in world units, in Box2D's plane like GetPosition (x and z with SetYisZ).
		/// The spin is the body's, so a point off its center moves even when GetVelocity is 0.
		Vec2f GetPointVelocity(Vec2f worldPoint) const;

	protected:
		friend PhysicsSystem;
		//Simulated state snapshots taken at each physics step; the PhysicsSystem
		//interpolates the entity's Transform between them every frame.
		Vec2f m_prevPosition;
		Vec2f m_currPosition;
		float m_prevRotation = 0.f;
		float m_currRotation = 0.f;
		//PhysicsSystem's sync list: the owning entity (null when not in the ECS),
		//and the place in the list of bodies to write (-1: at rest, not in it)
		EntityId m_entity = entt::null;
		int m_syncIndex = -1;
		/// @brief Ask PhysicsSystem to write this body's Transform on the next frame.
		void QueueSync();
	};
}
