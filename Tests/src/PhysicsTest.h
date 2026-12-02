#pragma once

#include <SandCastle.h>
#include <box2d/box2d.h>
#include <vector>

// Physics module test suite (Box2D v3 wrapper).
// Runs headless: no Engine::Init, no window. Each section is scoped so its
// bodies are destroyed before the next one starts.

namespace PhysicsTests
{
	static int passed = 0;
	static int failed = 0;

	inline void Check(bool condition, const char* name)
	{
		if (condition)
		{
			passed++;
			LOG_INFO("PASS: {0}", name);
		}
		else
		{
			failed++;
			LOG_ERROR("FAIL: {0}", name);
		}
	}

	inline bool Approx(float value, float expected, float epsilon = 0.05f)
	{
		return value > expected - epsilon && value < expected + epsilon;
	}

	inline bool Approx(SandCastle::Vec2f value, SandCastle::Vec2f expected, float epsilon = 0.05f)
	{
		return Approx(value.x, expected.x, epsilon) && Approx(value.y, expected.y, epsilon);
	}

	/// The corners of a regular polygon centered on the origin, counter-clockwise.
	inline std::vector<SandCastle::Vec2f> RegularPolygon(int corners, float radius)
	{
		std::vector<SandCastle::Vec2f> points;
		for (int i = 0; i < corners; i++)
			points.push_back(SandCastle::Math::AngleToVec(360.f * i / corners) * radius);
		return points;
	}

	/// Area of a simple polygon (either winding).
	inline float OutlineArea(const std::vector<SandCastle::Vec2f>& points)
	{
		float area = 0;
		for (size_t i = 0; i < points.size(); i++)
		{
			SandCastle::Vec2f p = points[i], q = points[(i + 1) % points.size()];
			area += p.x * q.y - q.x * p.y;
		}
		return std::abs(area * 0.5f);
	}
}

inline void PhysicsTest()
{
	using namespace SandCastle;
	using namespace PhysicsTests;

	Log::Instance()->Init();
	LOG_INFO("--Physics test suite--");

	//World
	{
		Check(b2World_IsValid(Physics::GetB2World()), "world is valid");
		Check(Physics::GetBodyCount() == 0, "world starts empty");
	}

	//Body lifetime
	{
		{
			StaticBody body(Vec2f(10, 5));
			Check(Physics::GetBodyCount() == 1, "body count after create");
		}
		Check(Physics::GetBodyCount() == 0, "body destroyed with scope");
	}

	//Collider AABB
	{
		StaticBody body(Vec2f(10, 5));
		body.AddCollider(makesptr<Box2D>(2.f, 2.f));
		b2AABB aabb = body.GetAABB();
		Check(Approx(aabb.lowerBound.x, 9) && Approx(aabb.lowerBound.y, 4)
			&& Approx(aabb.upperBound.x, 11) && Approx(aabb.upperBound.y, 6), "box collider AABB");

		body.AddCollider(makesptr<Circle2D>(3.f));
		aabb = body.GetAABB();
		Check(Approx(aabb.lowerBound.x, 7) && Approx(aabb.upperBound.y, 8), "multi-collider AABB is the union");
	}

	//Raycasts
	{
		Entity entityNear = Entity::Create();
		Entity entityFar = Entity::Create();

		StaticBody bodyNear(Vec2f(10, 5));
		bodyNear.userData.entityId = entityNear.GetId();
		bodyNear.AddCollider(makesptr<Box2D>(2.f, 2.f));

		StaticBody bodyFar(Vec2f(15, 5));
		bodyFar.userData.entityId = entityFar.GetId();
		bodyFar.AddCollider(makesptr<Box2D>(2.f, 2.f));

		RaycastResult hit;
		Physics::RaycastClosest(hit, Vec2f(0, 5), Vec2f(20, 5));
		Check(hit.hit, "raycast hits");
		Check(hit.entityId == entityNear.GetId(), "raycast reports the closest body");
		Check(Approx(hit.point, Vec2f(9, 5)), "raycast hit point");
		Check(Approx(hit.distance, 9.f), "raycast distance");
		Check(Approx(hit.normal, Vec2f(-1, 0)), "raycast normal");

		RaycastResult miss;
		Physics::RaycastClosest(miss, Vec2f(0, 20), Vec2f(20, 20));
		Check(!miss.hit && !miss, "raycast misses");

		std::vector<RaycastResult> all;
		Physics::RaycastAll(all, Vec2f(0, 5), Vec2f(20, 5));
		Check(all.size() == 2, "raycast all finds both bodies");

		entityNear.Destroy();
		entityFar.Destroy();
	}

	//Layer masks, including changing the layer after colliders exist
	{
		StaticBody body(Vec2f(10, 5)); //default layer 1
		body.AddCollider(makesptr<Box2D>(2.f, 2.f));

		RaycastResult hitLayer1;
		Physics::RaycastClosest(hitLayer1, Vec2f(0, 5), Vec2f(20, 5), Bitmask16(1));
		Check(hitLayer1.hit && hitLayer1.layer.flags == 1, "mask 1 hits layer 1 body");

		RaycastResult missLayer2;
		Physics::RaycastClosest(missLayer2, Vec2f(0, 5), Vec2f(20, 5), Bitmask16(2));
		Check(!missLayer2.hit, "mask 2 ignores layer 1 body");

		body.SetLayer(Bitmask16(2));

		RaycastResult hitLayer2;
		Physics::RaycastClosest(hitLayer2, Vec2f(0, 5), Vec2f(20, 5), Bitmask16(2));
		Check(hitLayer2.hit && hitLayer2.layer.flags == 2, "SetLayer after AddCollider updates live shapes");

		RaycastResult missLayer1;
		Physics::RaycastClosest(missLayer1, Vec2f(0, 5), Vec2f(20, 5), Bitmask16(1));
		Check(!missLayer1.hit, "old layer no longer matches after SetLayer");
	}

	//Named layers
	{
		Physics::AddLayer("terrain");
		Physics::AddLayer("actors");

		StaticBody body(Vec2f(10, 5), Physics::GetLayerMask("actors"));
		body.AddCollider(makesptr<Circle2D>(1.f));

		RaycastResult hit;
		Physics::RaycastClosest(hit, Vec2f(0, 5), Vec2f(20, 5), Physics::GetLayerMask("actors"));
		Check(hit.hit, "named layer mask hits");

		RaycastResult miss;
		Physics::RaycastClosest(miss, Vec2f(0, 5), Vec2f(20, 5), Physics::GetLayerMask("terrain"));
		Check(!miss.hit, "other named layer mask misses");
	}

	//Circle overlap
	{
		Entity entity = Entity::Create();
		StaticBody body(Vec2f(10, 5));
		body.userData.entityId = entity.GetId();
		body.AddCollider(makesptr<Box2D>(2.f, 2.f));

		std::vector<OverlapResult> results;
		Physics::CircleOverlap(results, Vec2f(8, 5), 2.f);
		Check(results.size() == 1 && results[0].entityId == entity.GetId(), "circle overlap finds body");
		Check(Approx(results[0].distance, 2.f), "circle overlap distance to body origin");

		results.clear();
		Physics::CircleOverlap(results, Vec2f(0, 0), 1.f);
		Check(results.empty(), "circle overlap far away finds nothing");

		entity.Destroy();
	}

	//Point inside
	{
		Entity entity = Entity::Create();
		StaticBody body(Vec2f(10, 5));
		body.userData.entityId = entity.GetId();
		body.AddCollider(makesptr<Box2D>(2.f, 2.f));

		std::vector<OverlapResult> results;
		Physics::PointInside(results, Vec2f(10.5f, 5.5f));
		Check(results.size() == 1 && results[0].entityId == entity.GetId(), "point inside box");
		Check(!results.empty() && results[0].layer.flags == 1, "point inside reports the layer");

		results.clear();
		Physics::PointInside(results, Vec2f(12, 5));
		Check(results.empty(), "point outside box");

		entity.Destroy();
	}

	//Body overlap
	{
		Entity entityA = Entity::Create();
		Entity entityB = Entity::Create();
		Entity entityC = Entity::Create();

		StaticBody bodyA(Vec2f(0, 0));
		bodyA.userData.entityId = entityA.GetId();
		bodyA.AddCollider(makesptr<Box2D>(2.f, 2.f));

		StaticBody bodyB(Vec2f(1, 0)); //overlaps A
		bodyB.userData.entityId = entityB.GetId();
		bodyB.AddCollider(makesptr<Box2D>(2.f, 2.f));

		StaticBody bodyC(Vec2f(10, 0)); //far away
		bodyC.userData.entityId = entityC.GetId();
		bodyC.AddCollider(makesptr<Box2D>(2.f, 2.f));

		std::vector<OverlapResult> results;
		bodyA.OverlappingBodies(results);
		Check(results.size() == 1 && results[0].entityId == entityB.GetId(),
			"body overlap finds only the overlapping other body");

		entityA.Destroy();
		entityB.Destroy();
		entityC.Destroy();
	}

	//Collider direct queries
	{
		StaticBody bodyA(Vec2f(0, 0));
		auto boxCollider = makesptr<Box2D>(2.f, 2.f);
		bodyA.AddCollider(boxCollider);

		Check(boxCollider->PointInside(Vec2f(0.5f, 0.5f)), "collider point inside");
		Check(!boxCollider->PointInside(Vec2f(3, 0)), "collider point outside");
		Check(boxCollider->CircleOverlap(Vec2f(2, 0), 1.5f), "collider circle overlap");
		Check(!boxCollider->CircleOverlap(Vec2f(5, 0), 1.f), "collider circle no overlap");
		Check(boxCollider->GetBody() == &bodyA, "collider knows its body");

		StaticBody bodyB(Vec2f(1.5f, 0));
		auto circleCollider = makesptr<Circle2D>(1.f);
		bodyB.AddCollider(circleCollider);
		Check(boxCollider->ColliderOverlap(circleCollider.get()), "collider vs collider overlap");

		StaticBody bodyC(Vec2f(10, 0));
		auto farCollider = makesptr<Circle2D>(1.f);
		bodyC.AddCollider(farCollider);
		Check(!boxCollider->ColliderOverlap(farCollider.get()), "collider vs collider no overlap");
	}

	//Concave polygon collider (triangulated, then merged into convex pieces)
	{
		StaticBody body(Vec2f(20, 20));
		auto polygon = makesptr<Polygon2D>();
		//L-shape, counter clockwise: [0,2]x[0,1] + [0,1]x[1,2]
		polygon->AddPoint(Vec2f(0, 0));
		polygon->AddPoint(Vec2f(2, 0));
		polygon->AddPoint(Vec2f(2, 1));
		polygon->AddPoint(Vec2f(1, 1));
		polygon->AddPoint(Vec2f(1, 2));
		polygon->AddPoint(Vec2f(0, 2));
		body.AddCollider(polygon);

		std::vector<OverlapResult> results;
		Physics::PointInside(results, Vec2f(20.5f, 20.5f));
		Check(results.size() == 1, "point in L-shape horizontal arm");

		results.clear();
		Physics::PointInside(results, Vec2f(20.5f, 21.5f));
		Check(results.size() == 1, "point in L-shape vertical arm");

		results.clear();
		Physics::PointInside(results, Vec2f(21.5f, 21.5f));
		Check(results.empty(), "point in L-shape notch is outside");
	}

	//Shape counts and masses (audit note 20): a convex outline is one Box2D shape, a concave one a few convex
	//pieces (not one per triangle), with the outline's area x density as mass
	{
		{
			DynamicBody body(Vec2f(500, 500));
			auto hexagon = makesptr<Polygon2D>(RegularPolygon(6, 1.f));
			body.AddCollider(hexagon);
			Check(hexagon->GetShapeCount() == 1, "convex 6-point Polygon2D is one shape");
			Check(Approx(body.GetMass(), OutlineArea(RegularPolygon(6, 1.f)), 0.01f), "convex Polygon2D mass = area x density");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			std::vector<Vec2f> clockwise = { {0, 0}, {0, 1}, {1, 1}, {1, 0}, {0, 0} }; //closed, clockwise
			auto square = makesptr<Polygon2D>(clockwise);
			body.AddCollider(square);
			Check(square->GetShapeCount() == 1, "clockwise closed square Polygon2D is one shape");
			Check(Approx(body.GetMass(), 1.f, 0.01f), "clockwise square mass");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			auto twelve = makesptr<Polygon2D>(RegularPolygon(12, 2.f));
			body.AddCollider(twelve);
			Check(twelve->GetShapeCount() == 2, "convex 12-point Polygon2D is two shapes (Box2D takes 8 corners)");
			Check(Approx(body.GetMass(), OutlineArea(RegularPolygon(12, 2.f)), 0.01f), "12-point Polygon2D keeps its area");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			std::vector<Vec2f> l = { {0, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 2}, {0, 2} };
			auto polygon = makesptr<Polygon2D>(l);
			body.AddCollider(polygon);
			Check(polygon->GetShapeCount() == 2, "L-shaped Polygon2D is two shapes (was 4 triangles)");
			Check(Approx(body.GetMass(), 3.f, 0.01f), "L-shaped Polygon2D mass = area x density");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			std::vector<Vec2f> u = { {0, 0}, {3, 0}, {3, 3}, {2, 3}, {2, 1}, {1, 1}, {1, 3}, {0, 3} };
			auto polygon = makesptr<Polygon2D>(u);
			polygon->SetMaterial(2.f, 0.6f, 0.f);
			body.AddCollider(polygon);
			Check(polygon->GetShapeCount() == 3, "U-shaped Polygon2D is three shapes (was 6 triangles)");
			Check(Approx(body.GetMass(), 14.f, 0.01f), "U-shaped Polygon2D mass = area x density 2");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			std::vector<Vec2f> star;
			for (int i = 0; i < 10; i++)
				star.push_back(Math::AngleToVec(36.f * i) * (i % 2 ? 1.f : 3.f));
			auto polygon = makesptr<Polygon2D>(star);
			body.AddCollider(polygon);
			Check(polygon->GetShapeCount() > 1 && polygon->GetShapeCount() < 8,
				"5-point star Polygon2D is fewer shapes than its 8 triangles");
			Check(Approx(body.GetMass(), OutlineArea(star), 0.01f), "star Polygon2D keeps its area");
		}
	}

	//Hull2D: convex hulls from points, one shape each
	{
		{
			DynamicBody body(Vec2f(500, 500));
			//A 4x3 rectangle's corners, with points inside and on its edges (ignored)
			std::vector<Vec2f> cloud = { {1, 1}, {0, 0}, {2, 2}, {4, 0}, {2, 0}, {4, 3}, {0, 1.5f}, {0, 3}, {3, 1} };
			auto hull = makesptr<Hull2D>(cloud);
			Check(hull->GetPieceCount() == 1, "Hull2D of a point cloud is one piece");
			body.AddCollider(hull);
			Check(hull->GetShapeCount() == 1, "Hull2D makes one shape");
			Check(Approx(body.GetMass(), 12.f, 0.01f), "Hull2D mass = hull area x density");
			Check(hull->PointInside(Vec2f(503.9f, 502.9f)), "Hull2D covers the hull's corner");
			Check(!hull->PointInside(Vec2f(504.5f, 501.f)), "Hull2D stops at the hull");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			//Compound: two hulls on one collider (what girlfriend's BurnCollider does by hand)
			auto hull = makesptr<Hull2D>();
			hull->AddHull({ {-3, 0}, {-1, 0}, {-1, 1}, {-3, 1} });
			hull->AddHull({ {1, 0}, {3, 0}, {2, 2} });
			body.AddCollider(hull);
			Check(hull->GetShapeCount() == 2, "compound Hull2D makes one shape per hull");
			Check(Approx(body.GetMass(), 4.f, 0.01f), "compound Hull2D mass is the sum of its hulls");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			auto hull = makesptr<Hull2D>(RegularPolygon(20, 5.f));
			body.AddCollider(hull);
			Check(hull->GetShapeCount() == 3, "20-corner Hull2D is cut into 3 pieces of up to 8 corners");
			Check(Approx(body.GetMass(), OutlineArea(RegularPolygon(20, 5.f)), 0.05f), "20-corner Hull2D keeps its area");
		}
		{
			DynamicBody sharp(Vec2f(500, 500));
			sharp.AddCollider(makesptr<Hull2D>(RegularPolygon(4, 1.f)));
			DynamicBody round(Vec2f(600, 500));
			round.AddCollider(makesptr<Hull2D>(RegularPolygon(4, 1.f), 0.25f));
			Check(round.GetMass() > sharp.GetMass() + 0.5f, "Hull2D radius rounds and grows the shape");
		}
	}

	//Offset colliders: compound bodies from boxes and circles placed in the body's frame
	{
		{
			StaticBody body(Vec2f(40, 40));
			body.AddCollider(makesptr<Box2D>(Vec2f(2, 1), Vec2f(3, 0), 90.f)); //turned: 1 wide, 2 tall at (43, 40)
			b2AABB aabb = body.GetAABB();
			Check(Approx(aabb.lowerBound.x, 42.5f) && Approx(aabb.upperBound.x, 43.5f)
				&& Approx(aabb.lowerBound.y, 39.f) && Approx(aabb.upperBound.y, 41.f), "offset turned Box2D AABB");
		}
		{
			StaticBody body(Vec2f(40, 40));
			body.AddCollider(makesptr<Circle2D>(1.f, Vec2f(0, 2)));
			b2AABB aabb = body.GetAABB();
			Check(Approx(aabb.lowerBound.x, 39.f) && Approx(aabb.upperBound.x, 41.f)
				&& Approx(aabb.lowerBound.y, 41.f) && Approx(aabb.upperBound.y, 43.f), "offset Circle2D AABB");
		}
		{
			DynamicBody body(Vec2f(500, 500));
			body.AddCollider(makesptr<Box2D>(Vec2f(1, 1), Vec2f(-1, 0)));
			body.AddCollider(makesptr<Box2D>(Vec2f(1, 1), Vec2f(3, 0)));
			Check(Approx(body.GetMass(), 2.f, 0.01f), "compound of offset boxes: mass is the sum");
			b2Vec2 center = b2Body_GetLocalCenterOfMass(body.GetB2Body());
			Check(Approx(Vec2f(center), Vec2f(1, 0), 0.01f), "compound of offset boxes: center of mass between them");
		}
	}

	//Kinematic transform updates
	{
		KinematicBody body; //at origin
		body.AddCollider(makesptr<Box2D>(4.f, 1.f)); //x in [-2,2], y in [-0.5,0.5]

		std::vector<OverlapResult> results;
		Physics::PointInside(results, Vec2f(0, 1.5f));
		Check(results.empty(), "point above unrotated box is outside");

		body.UpdateTransform(Vec3f(0, 0, 0), 90.f); //box becomes vertical
		Physics::PointInside(results, Vec2f(0, 1.5f));
		Check(results.size() == 1, "rotation rotates the collision shape");

		results.clear();
		body.UpdateTransform(Vec3f(30, 5, 0), 0.f);
		Physics::PointInside(results, Vec2f(30, 5));
		Check(results.size() == 1, "body moves with UpdateTransform");

		results.clear();
		body.UpdateTransform(Vec3f(30, 5, 0), 0.f); //same values: skip path
		Physics::PointInside(results, Vec2f(30, 5));
		Check(results.size() == 1, "redundant UpdateTransform is harmless");

		results.clear();
		body.SetYisZ(true);
		body.UpdateTransform(Vec3f(40, 999.f, 7.f), 0.f);
		Physics::PointInside(results, Vec2f(40, 7));
		Check(results.size() == 1, "YisZ uses z as the vertical axis");
	}

	//Move semantics
	{
		Entity entity = Entity::Create();
		{
			StaticBody bodyA(Vec2f(50, 50));
			bodyA.userData.entityId = entity.GetId();
			bodyA.AddCollider(makesptr<Box2D>(2.f, 2.f));

			StaticBody bodyB(std::move(bodyA));
			Check(Physics::GetBodyCount() == 1, "move keeps a single Box2D body");

			std::vector<OverlapResult> results;
			Physics::PointInside(results, Vec2f(50, 50));
			Check(results.size() == 1 && results[0].entityId == entity.GetId(),
				"moved body still queryable with same entity");

			StaticBody bodyC(Vec2f(60, 60));
			bodyC = std::move(bodyB);
			Check(Physics::GetBodyCount() == 1, "move assignment frees the overwritten body");

			results.clear();
			Physics::PointInside(results, Vec2f(50, 50));
			Check(results.size() == 1 && results[0].entityId == entity.GetId(),
				"move-assigned body still queryable");
		}
		Check(Physics::GetBodyCount() == 0, "no double destroy after moves");
		entity.Destroy();
	}

	//ClearCollider
	{
		StaticBody body(Vec2f(70, 0));
		body.AddCollider(makesptr<Box2D>(2.f, 2.f));

		RaycastResult beforeClear;
		Physics::RaycastClosest(beforeClear, Vec2f(60, 0), Vec2f(80, 0));
		Check(beforeClear.hit, "collider hit before clear");

		body.ClearCollider();
		RaycastResult afterClear;
		Physics::RaycastClosest(afterClear, Vec2f(60, 0), Vec2f(80, 0));
		Check(!afterClear.hit, "no hit after ClearCollider");

		body.AddCollider(makesptr<Circle2D>(1.f));
		RaycastResult reAdded;
		Physics::RaycastClosest(reAdded, Vec2f(60, 0), Vec2f(80, 0));
		Check(reAdded.hit && Approx(reAdded.distance, 9.f), "collider re-added after clear");
	}

	//Bodies as ECS components: stable addresses, destruction
	{
		Entity entity = Entity::Create();
		StaticBody* body = entity.AddGet<StaticBody>(Vec2f(80.f, 0.f));
		body->userData.entityId = entity.GetId();
		body->AddCollider(makesptr<Box2D>(2.f, 2.f));

		Collider::UserData* stableAddress = &body->userData;
		std::vector<Entity> dummies;
		for (int i = 0; i < 200; i++)
		{
			Entity dummy = Entity::Create();
			dummy.Add<StaticBody>(Vec2f(200.f + i, 200.f));
			dummies.emplace_back(dummy);
		}
		Check(&entity.Get<StaticBody>()->userData == stableAddress,
			"component address stable after 200 insertions");

		std::vector<OverlapResult> results;
		Physics::PointInside(results, Vec2f(80, 0));
		Check(results.size() == 1 && results[0].entityId == entity.GetId(), "ECS-stored body queryable");

		for (auto& dummy : dummies)
		{
			dummy.Destroy();
		}
		results.clear();
		Physics::PointInside(results, Vec2f(80, 0));
		Check(results.size() == 1, "body survives sibling component removal");

		entity.Destroy();
		Check(Physics::GetBodyCount() == 0, "ECS destroy frees Box2D bodies");
	}

	//Dynamic simulation (headless: the world is stepped manually)
	{
		Physics::SetGravity(Vec2f(0, -10));
		Check(Approx(Physics::GetGravity(), Vec2f(0, -10)), "gravity set/get");

		StaticBody ground(Vec2f(0, 0));
		ground.AddCollider(makesptr<Box2D>(20.f, 1.f)); //top at y = 0.5

		DynamicBody faller(Vec2f(0, 5));
		faller.AddCollider(makesptr<Box2D>(1.f, 1.f));
		Check(Approx(faller.GetPosition(), Vec2f(0, 5)), "dynamic body starts where created");

		for (int i = 0; i < 30; i++) Physics::Step(1.f / 60.f);
		Check(faller.GetPosition().y < 4.9f, "gravity pulls the body down");

		for (int i = 0; i < 300; i++) Physics::Step(1.f / 60.f);
		Check(Approx(faller.GetPosition().y, 1.f, 0.1f), "body comes to rest on the ground");
		Check(Approx(faller.GetVelocity(), Vec2f(0, 0), 0.1f), "resting body has no velocity");

		//Velocity and impulses, isolated from gravity
		DynamicBody mover(Vec2f(50, 50));
		mover.AddCollider(makesptr<Box2D>(1.f, 1.f)); //density 1: mass 1
		mover.SetGravityScale(0.f);
		Check(Approx(mover.GetMass(), 1.f), "mass computed from collider (density 1)");

		mover.SetVelocity(Vec2f(2, 0));
		Check(Approx(mover.GetVelocity(), Vec2f(2, 0)), "velocity set/get");
		for (int i = 0; i < 60; i++) Physics::Step(1.f / 60.f);
		Check(Approx(mover.GetPosition(), Vec2f(52, 50), 0.15f), "velocity moves the body");
		Check(Approx(mover.GetPosition().y, 50.f, 0.05f), "gravity scale 0 cancels gravity");

		mover.SetVelocity(Vec2f(0, 0));
		mover.ApplyImpulse(Vec2f(0, 3));
		Physics::Step(1.f / 60.f);
		Check(Approx(mover.GetVelocity(), Vec2f(0, 3), 0.1f), "impulse changes velocity by impulse/mass");

		//Rotation
		DynamicBody spinner(Vec2f(80, 80));
		spinner.AddCollider(makesptr<Box2D>(1.f, 1.f));
		spinner.SetGravityScale(0.f);
		spinner.SetAngularVelocity(90.f);
		Check(Approx(spinner.GetAngularVelocity(), 90.f, 0.5f), "angular velocity set/get (degrees)");
		for (int i = 0; i < 30; i++) Physics::Step(1.f / 60.f);
		Check(Approx(spinner.GetRotation(), 45.f, 2.f), "angular velocity rotates the body (CCW positive)");

		DynamicBody locked(Vec2f(90, 90));
		locked.AddCollider(makesptr<Box2D>(1.f, 1.f));
		locked.SetGravityScale(0.f);
		locked.SetFixedRotation(true);
		locked.SetAngularVelocity(90.f);
		for (int i = 0; i < 30; i++) Physics::Step(1.f / 60.f);
		Check(Approx(locked.GetRotation(), 0.f), "fixed rotation never rotates");

		//Teleporting a sleeping dynamic body wakes it (audit note 22)
		Check(!b2Body_IsAwake(faller.GetB2Body()), "resting body falls asleep");
		faller.UpdateTransform(Vec3f(0, 8, 0), 0.f);
		Check(b2Body_IsAwake(faller.GetB2Body()), "teleport wakes a sleeping dynamic body");
		for (int i = 0; i < 30; i++) Physics::Step(1.f / 60.f);
		Check(faller.GetPosition().y < 7.f, "teleported body falls from its new place");
	}

	//Kinematic bodies follow a target with a velocity, not by teleport (audit note 21).
	//Headless: FollowTransform is what PhysicsSystem calls before each step.
	{
		const float dt = 1.f / 60.f;
		Physics::SetGravity(Vec2f(0, -10));

		KinematicBody fresh;
		fresh.FollowTransform(Vec3f(200, 3, 0), 0.f, dt);
		Check(Approx(fresh.GetPosition(), Vec2f(200, 3), 0.001f), "first follow places the body at once");

		KinematicBody platform;
		platform.AddCollider(makesptr<Box2D>(6.f, 1.f)); //top at y = 0.5
		platform.FollowTransform(Vec3f(100, 0, 0), 0.f, dt);

		DynamicBody rider(Vec2f(100, 1.5f));
		rider.AddCollider(makesptr<Box2D>(1.f, 1.f));
		for (int i = 0; i < 120; i++)
		{
			platform.FollowTransform(Vec3f(100, 0, 0), 0.f, dt);
			Physics::Step(dt);
		}
		Check(Approx(rider.GetPosition().y, 1.f, 0.1f), "box rests on the kinematic platform");
		Check(!b2Body_IsAwake(rider.GetB2Body()), "box on a still platform falls asleep");
		Check(Approx(b2Body_GetLinearVelocity(platform.GetB2Body()).x, 0.f, 0.0001f), "still platform has no velocity");

		//Two steps to the target: the first covers half the way
		platform.FollowTransform(Vec3f(100.1f, 0, 0), 0.f, dt * 2.f);
		Physics::Step(dt);
		Check(Approx(platform.GetPosition().x, 100.05f, 0.001f), "follow spreads the way over the remaining steps");
		platform.FollowTransform(Vec3f(100.1f, 0, 0), 0.f, dt);
		Physics::Step(dt);
		Check(Approx(platform.GetPosition().x, 100.1f, 0.001f), "follow reaches the target on the last step");

		//Move the platform 2 units right over 1 s through its target
		float riderStart = rider.GetPosition().x;
		float platformVelocity = 0.f;
		for (int i = 0; i < 60; i++)
		{
			platform.FollowTransform(Vec3f(100.1f + 2.f * (i + 1) / 60.f, 0, 0), 0.f, dt);
			Physics::Step(dt);
			if (i == 30) platformVelocity = b2Body_GetLinearVelocity(platform.GetB2Body()).x;
		}
		Check(Approx(platformVelocity, 2.f, 0.01f), "moving platform has a real velocity");
		Check(Approx(platform.GetPosition().x, 102.1f, 0.001f), "platform reaches its target");
		Check(rider.GetPosition().x - riderStart > 1.f, "platform wakes and carries the box resting on it");

		//Target reached: the platform stops instead of drifting on
		for (int i = 0; i < 30; i++)
		{
			platform.FollowTransform(Vec3f(102.1f, 0, 0), 0.f, dt);
			Physics::Step(dt);
		}
		Check(Approx(platform.GetPosition().x, 102.1f, 0.001f), "platform stops at its target");

		//Rotation follows too (degrees, CCW)
		for (int i = 0; i < 30; i++)
		{
			platform.FollowTransform(Vec3f(102.1f, 0, 0), 30.f * (i + 1) / 30.f, dt);
			Physics::Step(dt);
		}
		Check(Approx(platform.GetRotation(), 30.f, 0.1f), "platform rotation follows its target");

		//UpdateTransform stays a teleport, and stops the body
		platform.UpdateTransform(Vec3f(300, 0, 0), 0.f);
		Check(Approx(platform.GetPosition(), Vec2f(300, 0), 0.001f), "kinematic UpdateTransform teleports");
		Physics::Step(dt);
		Check(Approx(platform.GetPosition(), Vec2f(300, 0), 0.001f), "teleported kinematic body doesn't move on");
	}

	//PhysicsSystem writes only the bodies that moved (Box2D's move events, audit note 24)
	{
		const float dt = Physics::GetStepTime();
		Physics::SetGravity(Vec2f(0, -10));
		StaticBody ground(Vec2f(1000, 0));
		ground.AddCollider(makesptr<Box2D>(40.f, 1.f)); //top at y = 0.5

		//One body made before the system (a game's Init), one after
		Entity early = Entity::Create();
		early.Add<Transform>();
		DynamicBody* earlyBody = early.AddGet<DynamicBody>(Vec2f(990, 3));
		earlyBody->AddCollider(makesptr<Box2D>(1.f, 1.f));
		{
			PhysicsSystem system;
			Entity late = Entity::Create();
			late.Add<Transform>();
			DynamicBody* lateBody = late.AddGet<DynamicBody>(Vec2f(1010, 3));
			lateBody->AddCollider(makesptr<Box2D>(1.f, 1.f));

			system.Advance(0.f);
			Check(system.GetSyncedCount() == 2, "bodies added before and after the system are synced once");
			Check(Approx(early.Get<Transform>()->GetPosition().x, 990.f) && Approx(early.Get<Transform>()->GetPosition().y, 3.f), "an added body's Transform snaps to it");
			system.Advance(0.f);
			Check(system.GetSyncedCount() == 0, "a body that hasn't stepped isn't written again");

			for (int i = 0; i < 300; i++) system.Advance(dt);
			Check(!b2Body_IsAwake(earlyBody->GetB2Body()) && !b2Body_IsAwake(lateBody->GetB2Body()), "both bodies settle and sleep");
			Check(system.GetSyncedCount() == 0, "sleeping bodies aren't synced");
			Check(Approx(late.Get<Transform>()->GetPosition().y, lateBody->GetPosition().y, 0.0001f),
				"a body that falls asleep gets its last write at rest");

			//Prove it: a sleeping body's Transform is left alone
			early.Get<Transform>()->SetPosition(-500, -500, 0);
			for (int i = 0; i < 10; i++) system.Advance(dt);
			Check(Approx(early.Get<Transform>()->GetPosition().x, -500.f), "a sleeping body's Transform isn't written");

			//Wake one: it alone is synced, and its Transform follows it up
			float restY = lateBody->GetPosition().y;
			lateBody->ApplyImpulse(Vec2f(0, 5));
			system.Advance(dt);
			Check(system.GetSyncedCount() == 1, "a woken body is synced, the sleeping one isn't");
			system.Advance(dt);
			Check(late.Get<Transform>()->GetPosition().y > restY + 0.01f, "a woken body's Transform follows it");
			Check(Approx(early.Get<Transform>()->GetPosition().x, -500.f), "the sleeping body still isn't written");

			for (int i = 0; i < 300; i++) system.Advance(dt);
			Check(system.GetSyncedCount() == 0, "the woken body sleeps again and leaves the sync");
			Check(Approx(late.Get<Transform>()->GetPosition().y, lateBody->GetPosition().y, 0.0001f),
				"it lands on its rest state");

			//A teleport is written on the next frame, with no step
			lateBody->UpdateTransform(Vec3f(1010, 6, 0), 0.f);
			system.Advance(0.f);
			Check(system.GetSyncedCount() == 1 && Approx(late.Get<Transform>()->GetPosition().y, 6.f, 0.0001f),
				"a teleported body's Transform is written at once");

			//Destroyed while moving: it leaves the sync list
			system.Advance(dt);
			late.Destroy();
			system.Advance(dt);
			system.Advance(dt);
			Check(system.GetSyncedCount() == 0, "a destroyed moving body leaves the sync");
		}
		early.Destroy();
		Check(Physics::GetBodyCount() == 1, "only the ground is left");
	}

	if (failed == 0)
	{
		LOG_INFO("--Physics tests: {0} passed, 0 failed--", passed);
	}
	else
	{
		LOG_ERROR("--Physics tests: {0} passed, {1} FAILED--", passed, failed);
	}
}
