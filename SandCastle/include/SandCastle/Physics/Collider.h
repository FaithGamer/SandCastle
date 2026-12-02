#pragma once

#include <vector>
#include <earcut/earcut.hpp>
#include <box2d/box2d.h>
#include "SandCastle/Core/Vec.h"
#include "SandCastle/ECS/EntityId.h"
#include "SandCastle/Render/WireRender.h"

namespace mapbox {
	namespace util {

		template <>
		struct nth<0, SandCastle::Vec3f> {
			inline static auto get(const SandCastle::Vec3f& t) {
				return t.x;
			};
		};
		template <>
		struct nth<1, SandCastle::Vec3f> {
			inline static auto get(const SandCastle::Vec3f& t) {
				return t.y;
			};
		};

		template <>
		struct nth<0, SandCastle::Vec2f> {
			inline static auto get(const SandCastle::Vec2f& t) {
				return t.x;
			};
		};
		template <>
		struct nth<1, SandCastle::Vec2f> {
			inline static auto get(const SandCastle::Vec2f& t) {
				return t.y;
			};
		};
	}
}

namespace SandCastle
{
	struct Body;
	struct ColliderRender;

	/// @brief For internal use: build a GJK proxy from any live Box2D shape (circle, capsule, segment or polygon).
	b2ShapeProxy GetShapeProxy(b2ShapeId shapeId);

	/// @brief For internal use: boundary-inclusive point test against a live Box2D shape
	/// (same tolerance as overlap queries, unlike the exact-zero b2Shape_TestPoint).
	bool ShapeOverlapsPoint(b2ShapeId shapeId, Vec2f point);

	/// @brief Interface class for colliders, need to be added to a Body.
	/// Concrete shapes: Box2D, Circle2D (both with an optional local offset), Hull2D (convex hulls) and
	/// Polygon2D (any simple outline). Geometry is fixed once the collider has been added to a Body.
	/// Every collider is in the body's local frame: several colliders with offsets on one Body make a compound body.
	/// Cost: contacts grow with shapes x shapes per touching pair, so fewer Box2D shapes per body is cheaper.
	/// GetShapeCount() says how many a collider made. A subclass creates its shapes in CreateShapes; the body's mass is
	/// computed once, after CreateShapes (the def it receives has updateBodyMass = false).
	class Collider
	{
	public:
		/// @brief What a Box2D body points back to: its owning entity (Body::userData), set
		/// automatically when the Body is added to an entity.
		struct UserData
		{
			EntityId entityId = EntityId(0);
		};
		virtual ~Collider() {}

		/// @brief Set the physics material: before AddCollider it goes into the shapes made then;
		/// after, it changes the live shapes (and a DynamicBody's mass, when the density changes).
		/// Density drives DynamicBody mass. Defaults: density 1, friction 0.6, restitution 0.
		/// Friction and restitution apply to contacts made from then on.
		void SetMaterial(float density, float friction, float restitution);

		/// @brief For internal use: true if any of this collider's shapes overlaps the given proxy (world space).
		bool ProxyOverlap(const b2ShapeProxy& proxy, b2Transform proxyTransform);
		/// @brief True if any shape of `collider` overlaps any shape of this collider. Both must be attached to a Body.
		bool ColliderOverlap(Collider* collider);
		/// @brief True if the given world-space circle overlaps this collider. Must be attached to a Body.
		bool CircleOverlap(Vec2f point, float radius);
		/// @brief True if the given world-space point is inside this collider. Must be attached to a Body.
		bool PointInside(Vec2f point);
		/// @brief Combined world AABB of every Box2D shape created by this collider.
		b2AABB GetAABB();
		/// @brief Build the debug wireframe for this collider.
		virtual void SetupRender(ColliderRender* render) = 0;

		/// @brief The Body this collider is attached to, nullptr if none.
		Body* GetBody()
		{
			return m_body;
		}
		/// @brief Number of Box2D shapes this collider created on its Body (0 before AddCollider).
		size_t GetShapeCount() const
		{
			return m_shapes.size();
		}
	protected:
		friend Body;
		/// @brief Create the Box2D shapes on the body (add their ids to m_shapes). Called once by Body::AddCollider.
		/// `def` has the material and filter, and updateBodyMass = false: SetBody updates the mass once afterwards.
		virtual void CreateShapes(const b2ShapeDef& def) = 0;
		void SetBody(Body* body, const b2Filter& filter);
		void SetFilter(const b2Filter& filter);
		void DestroyShapes();

		Body* m_body = nullptr;
		std::vector<b2ShapeId> m_shapes;
		//Box2D defaults, applied to the shape def in SetBody
		float m_density = 1.f;
		float m_friction = 0.6f;
		float m_restitution = 0.f;
	};


	struct ColliderRender
	{

		ColliderRender(ColliderRender&& collider)  noexcept :
			wire(collider.wire)
		{

		}
		ColliderRender(Collider* collider)
		{
			collider->SetupRender(this);
		}
		sptr<WireRender> wire;
	};

	/// @brief Box collider: one Box2D polygon. Centered on the body, or placed at a local offset and angle.
	class Box2D : public Collider
	{

	public:
		/// @brief Create a box of dimension 1x1
		Box2D();
		Box2D(Vec2f dimensions);
		Box2D(float width, float height);
		/// @brief A box of `dimensions` centered at `offset` in the body's frame, turned by `angleDegrees`
		/// (counter-clockwise). For compound bodies: several offset colliders on one Body.
		Box2D(Vec2f dimensions, Vec2f offset, float angleDegrees = 0.f);

		void SetupRender(ColliderRender* render) override;

	protected:
		void CreateShapes(const b2ShapeDef& def) override;

	private:
		b2Polygon m_polygon;
	};

	/// @brief Circle collider. Centered on the body, or at a local offset.
	class Circle2D : public Collider
	{

	public:
		/// @brief Create circle of radius 1
		Circle2D();
		Circle2D(float radius);
		/// @brief A circle centered at `offset` in the body's frame (compound bodies).
		Circle2D(float radius, Vec2f offset);

		void SetupRender(ColliderRender* render) override;

	protected:
		void CreateShapes(const b2ShapeDef& def) override;

	private:
		b2Circle m_circle;

	};

	/// @brief Convex hull collider: the convex hull of each point set given, in the body's frame. The cheap way to a
	/// body of any convex outline, or (several hulls) a compound body. One Box2D polygon per hull; a hull with more
	/// than 8 corners (Box2D's B2_MAX_POLYGON_VERTICES) is cut into a few convex pieces. Points inside the hull are
	/// ignored, so the order doesn't matter. Close points are welded and collinear ones dropped (b2ComputeHull):
	/// a hull of fewer than 3 distinct, non-collinear points is skipped with an error.
	class Hull2D : public Collider
	{
	public:
		/// @brief No hull yet: AddHull before adding it to a Body.
		Hull2D();
		/// @brief One hull around `points`. `radius` rounds its corners (Box2D rounded polygon): the shape grows by it.
		Hull2D(std::vector<Vec2f> points, float radius = 0.f);

		/// @brief Add a hull around `points` (another convex piece of a compound body). Before AddCollider only.
		void AddHull(const std::vector<Vec2f>& points);
		/// @brief Add a hull already computed by b2ComputeHull. Before AddCollider only.
		void AddHull(const b2Hull& hull);
		/// @brief Round every piece's corners by `radius` (the shape grows by it). Before AddCollider only.
		void SetRadius(float radius);
		/// @brief Number of convex pieces (Box2D shapes it makes): one per hull, more for hulls over 8 corners.
		size_t GetPieceCount() const;

		void SetupRender(ColliderRender* render) override;

	protected:
		void CreateShapes(const b2ShapeDef& def) override;

	private:
		std::vector<b2Hull> m_pieces;
		float m_radius = 0.f;
	};

	/// @brief Polygon collider from an outline (a simple polygon, concave or not, either winding, no holes).
	/// Made when the collider is added to a Body: a convex outline becomes one Box2D polygon (cut in a few pieces
	/// over 8 corners); a concave one is triangulated (earcut) and the triangles merged into as few convex pieces of
	/// up to 8 corners as the merge finds (Hertel-Mehlhorn), one Box2D shape each. Same area, so same mass.
	/// For a convex shape, Hull2D says so directly and costs nothing to build.
	class Polygon2D : public Collider
	{
	public:
		Polygon2D();
		Polygon2D(std::vector<Vec2f> points);

		void SetupRender(ColliderRender* render) override;

		/// @brief Counter Clockwise Winding order
		/// @param point
		void AddPoint(Vec2f point);
		void SetPoints(std::vector<Vec2f>& points);

	protected:
		void CreateShapes(const b2ShapeDef& def) override;

	private:
		std::vector<std::vector<Vec2f>> m_points;
	};
}
