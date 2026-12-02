#pragma once

#include <SandCastle.h>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

/*

Physics performance / limitations bench. Two entry points (main.cpp):

1) PhysicsBench(): interactive.
A big U-shaped bucket (three kinematic walls) spans almost the whole screen,
and an emitter at the cursor rains dynamic shapes into it. Everything is
tuned live from an ImGui window to find where the simulation breaks down:
body count, solver sub-steps, sleeping, continuous collision, restitution...

- A/D: rotate the bucket (kinematic: the walls turn with a real velocity and carry the pile).
- ImGui "Physics bench" window:
	* emit rate (bodies per second, spawned at the cursor)
	* emitted shape (not retroactive):
		circle / box: one shape per body
		hulls:     girlfriend's burn objects, 1-3 convex hulls per body
		6 boxes:   the same objects as a 2x3 grid of offset boxes (girlfriend's old greedy boxes)
		polygon2D: the same hulls through the engine's Polygon2D, one per hull (n-2 triangles each before #27,
		           one shape each since: a convex outline is one Box2D polygon)
		hull2D:    the same hulls through one engine Hull2D per body (what girlfriend's BurnCollider does by hand)
	* size, material: density, friction, restitution     (not retroactive)
	* body: gravity scale, linear damping, fixed rotation, bullet (CCD)
	* world: gravity, solver sub-steps, sleeping, continuous collision
	* live counters: bodies, shapes, contacts, islands, fps/frame time
	* clear all emitted bodies (the bucket stays)

Contacts grow with shapes x shapes per touching pair: compare "hulls",
"6 boxes", "polygon2D" and "hull2D" at the same body count.

2) PhysicsBenchRun(count, shape, seconds, physicsStep, subSteps): scripted, logged.
In main.cpp, in place of the other tests: PhysicsBenchRun(1000, PhysicsBenchShape::Hulls);
No input. girlfriend's burn pile, the same scene as the #21 audit's bench2
(side-session notes, 21-physics-audit/bench2.cpp): 32 length units per meter,
gravity -420, max speed 3000, a static floor, two walls and a shelf, `count`
bodies spawned at once at seeded positions (mt19937(1234), same draws as
bench2). It runs `seconds` of simulated time (a fixed number of physics steps,
at the physics step rate: Physics::SetStepRate, 60 Hz by default),
then logs (console and logfile.txt) one result block:

	PhysicsBench run: n=1000 shapes=1443 mode=hulls dt=0.0167 sub=4 steps=600 ...
	  box2d step (ms/step):      avg  p50  p95  peak   <- b2World_Step alone (b2World_GetProfile)
	  physics system (ms/frame): avg  p95  peak         <- PhysicsSystem::Update: all steps of a frame + snapshot + sync
	  around box2d (ms/frame):   avg  p95  peak         <- the same minus b2World_Step: snapshot and Transform sync
	  per sim-second: box2d X ms, engine path Y ms (raw) <- cost of one simulated second (compares step rates);
	                                                       the raw engine path moves with fps (every frame interpolates)
	    = step frames + interpolation-only frames        <- the raw number, split
	  per sim-second at 60 fps: engine path Z ms        <- step frames + interpolation ms/frame x 60: fps-independent
	  t=2 s: awake=... of ... bodies (... fell out of the sandbox, removed)   <- every 2 simulated seconds
	  end: bodies left, removed, contacts, awake bodies, real time, steps/s

The engine rows come from the Systems profiler (Systems::SetProfilingEnabled),
which is compiled out of Distrib: run it in Release. Since #24 the physics step
runs in PhysicsSystem::Update (its own rate, not FixedUpdate): the engine rows
before #24 were split into fixed/snapshot/sync; "per sim-second" compares across. The first step is the
peak (every body spawns at once): compare avg and p95. The bench keeps running
after the result (the pile stays on screen); close the window when done.

Sleep (#33): the sandbox holds about half of 1000 objects. The rest spills over
the walls (they end at y 180, spawns go up to y 320, overlapping spawns are
pushed apart) and used to fall forever at the max speed, awake, so the run
ended on awake=1000. Bodies below y -400 are now destroyed (counted as
removed): the ~470 left pile up and fall asleep after ~7 s, so run 30 s to see
awake= reach 0. A deeper pile (all 1000 kept, taller walls) settles far slower:
it is one island, and a few bodies still creeping at a few px/s keep it all
awake (Box2D sleeps a whole island or nothing). Details: audit note 24, #33.

Shapes: Circle and Box are a one-shape baseline (24 px), Hulls is girlfriend
today, Boxes the old 6-box version, Polygon2D what the engine's Polygon2D makes
of the same hulls (audit note 20's before/after: triangles before #27, one
shape per hull since), Hull2D the engine collider girlfriend can replace its
BurnCollider with (should match Hulls).

*/

namespace PhysicsBenchImpl
{
	using namespace SandCastle;

	/// @brief What each emitted body is made of.
	enum class BenchShape
	{
		Circle,		//one circle (single shape)
		Box,		//one box (single shape)
		Hulls,		//girlfriend's burn objects: 1-3 convex hulls
		Boxes,		//the same objects as a 2x3 grid of offset boxes
		Polygon2D,	//the same hulls through the engine's Polygon2D, one per hull
		Hull2D		//the same hulls through one engine Hull2D per body
	};

	inline const char* ShapeName(BenchShape shape)
	{
		switch (shape)
		{
		case BenchShape::Circle: return "circle";
		case BenchShape::Box: return "box";
		case BenchShape::Hulls: return "hulls";
		case BenchShape::Boxes: return "boxes";
		case BenchShape::Polygon2D: return "polygon2D";
		case BenchShape::Hull2D: return "hull2D";
		}
		return "?";
	}

	/// @brief One of girlfriend's burn objects, in pixels (its body space).
	/// Hulls and materials from the #21 audit's hulls.txt and bench2.
	struct BenchObject
	{
		const char* name;
		float density;
		float friction;
		float restitution;
		std::vector<std::vector<Vec2f>> hulls;
	};

	inline const std::vector<BenchObject>& Objects()
	{
		static const std::vector<BenchObject> objects = {
			{ "crate", 1.f, 0.6f, 0.05f, {
				{ {-14, -12}, {14, -12}, {14, 12}, {-14, 12} } } },
			{ "log", 1.f, 0.6f, 0.05f, {
				{ {-22, -5}, {-21, -6}, {21, -6}, {22, -5}, {22, 5}, {21, 6}, {-21, 6}, {-22, 5} } } },
			{ "heart", 0.4f, 0.5f, 0.1f, {
				{ {-11, -1}, {-8, -5}, {1, -9}, {8, -5}, {11, -1}, {9, 7}, {-9, 7}, {-11, 5} } } },
			{ "plushie", 0.6f, 0.8f, 0.15f, {
				{ {-12, -7}, {-3, -14}, {3, -14}, {12, -7}, {12, -3}, {10, -1}, {-10, -1}, {-12, -3} },
				{ {-9, 2}, {-6, -1}, {6, -1}, {9, 2}, {11, 12}, {9, 14}, {-9, 14}, {-11, 12} } } },
			{ "donut", 0.7f, 0.7f, 0.2f, {
				{ {-12, -5}, {-5, -12}, {5, -12}, {12, -5}, {12, 5}, {5, 12}, {-5, 12}, {-12, 5} } } },
			{ "chair", 1.f, 0.6f, 0.05f, {
				{ {-12.5f, -17.5f}, {-8.5f, -17.5f}, {-8.5f, -0.5f}, {-12.5f, -0.5f} },
				{ {-8.5f, -4.5f}, {8.5f, -4.5f}, {8.5f, -0.5f}, {-8.5f, -0.5f} },
				{ {8.5f, -17.5f}, {12.5f, -17.5f}, {12.5f, 17.5f}, {8.5f, 17.5f} } } },
			{ "rock", 2.5f, 0.7f, 0.f, {
				{ {-9, -7}, {9, -7}, {10, 1}, {7, 5}, {3, 7}, {-3, 7}, {-7, 5}, {-10, 1} } } },
		};
		return objects;
	}

	/// @brief Bounds of an object (all its hulls), in pixels.
	inline void ObjectBounds(const BenchObject& object, Vec2f& min, Vec2f& max)
	{
		min = Vec2f(1e9f, 1e9f);
		max = Vec2f(-1e9f, -1e9f);
		for (auto& hull : object.hulls)
		{
			for (auto& p : hull)
			{
				min.x = std::min(min.x, p.x);
				min.y = std::min(min.y, p.y);
				max.x = std::max(max.x, p.x);
				max.y = std::max(max.y, p.y);
			}
		}
	}

	/// @brief Bench-local collider made of several convex pieces at offsets, like
	/// girlfriend's BurnCollider (girlfriend/src/system/BurnSysShared.h). Mass is
	/// computed once from all the pieces. No debug wire.
	class PiecesCollider : public Collider
	{
	public:
		std::vector<b2Polygon> pieces;

		void SetupRender(ColliderRender* render) override
		{
			render->wire = nullptr;
		}

	protected:
		void CreateShapes(const b2ShapeDef& def) override
		{
			b2ShapeDef d = def;
			d.updateBodyMass = false;
			const b2BodyId body = m_body->GetB2Body();
			for (const b2Polygon& piece : pieces)
			{
				m_shapes.emplace_back(b2CreatePolygonShape(body, &d, &piece));
			}
			b2Body_ApplyMassFromShapes(body);
		}
	};

	/// @brief Size of the one-shape baseline (circle diameter, box side), in pixels.
	constexpr float kSingleSize = 24.f;

	/// @brief Add the colliders of `object` built as `shape` to the body, scaled
	/// from pixels by `scale`. Circle and Box ignore the object (one shape).
	/// @return the body's Box2D shape count.
	inline int AddObjectColliders(DynamicBody* body, const BenchObject& object, BenchShape shape, float scale,
		float density, float friction, float restitution)
	{
		switch (shape)
		{
		case BenchShape::Circle:
		case BenchShape::Box:
		{
			sptr<Collider> collider;
			if (shape == BenchShape::Circle)
				collider = makesptr<Circle2D>(kSingleSize * 0.5f * scale);
			else
				collider = makesptr<Box2D>(kSingleSize * scale, kSingleSize * scale);
			collider->SetMaterial(density, friction, restitution);
			body->AddCollider(collider);
			break;
		}
		case BenchShape::Hulls:
		{
			auto collider = makesptr<PiecesCollider>();
			for (auto& hull : object.hulls)
			{
				b2Vec2 points[B2_MAX_POLYGON_VERTICES];
				int count = std::min((int)hull.size(), B2_MAX_POLYGON_VERTICES);
				for (int i = 0; i < count; i++)
				{
					points[i] = b2Vec2{ hull[i].x * scale, hull[i].y * scale };
				}
				b2Hull h = b2ComputeHull(points, count);
				collider->pieces.push_back(b2MakePolygon(&h, 0.f));
			}
			collider->SetMaterial(density, friction, restitution);
			body->AddCollider(collider);
			break;
		}
		case BenchShape::Boxes:
		{
			//2x3 grid over the object's bounds, the long side cut in 3
			Vec2f min, max;
			ObjectBounds(object, min, max);
			Vec2f size = (max - min) * scale;
			int cols = size.x >= size.y ? 3 : 2;
			int rows = 6 / cols;
			float hw = size.x / cols * 0.5f;
			float hh = size.y / rows * 0.5f;
			auto collider = makesptr<PiecesCollider>();
			for (int r = 0; r < rows; r++)
			{
				for (int c = 0; c < cols; c++)
				{
					b2Vec2 center{ min.x * scale + hw * (2 * c + 1), min.y * scale + hh * (2 * r + 1) };
					collider->pieces.push_back(b2MakeOffsetBox(hw, hh, center, b2Rot_identity));
				}
			}
			collider->SetMaterial(density, friction, restitution);
			body->AddCollider(collider);
			break;
		}
		case BenchShape::Polygon2D:
		{
			//One engine Polygon2D per hull (triangles before #27, one convex shape each since)
			for (auto& hull : object.hulls)
			{
				std::vector<Vec2f> points;
				for (auto& p : hull)
				{
					points.emplace_back(p.x * scale, p.y * scale);
				}
				auto collider = makesptr<Polygon2D>(points);
				collider->SetMaterial(density, friction, restitution);
				body->AddCollider(collider);
			}
			break;
		}
		case BenchShape::Hull2D:
		{
			//One engine Hull2D holding every hull: one shape per hull, one mass update
			auto collider = makesptr<Hull2D>();
			for (auto& hull : object.hulls)
			{
				std::vector<Vec2f> points;
				for (auto& p : hull)
				{
					points.emplace_back(p.x * scale, p.y * scale);
				}
				collider->AddHull(points);
			}
			collider->SetMaterial(density, friction, restitution);
			body->AddCollider(collider);
			break;
		}
		}
		return b2Body_GetShapeCount(body->GetB2Body());
	}

	/// @brief Create a dynamic body entity for `object` as `shape` at `position`
	/// (pixels scaled by `scale`), rotated by `degrees`. Drawn as one sprite sized to
	/// the object's bounds (approximate for compound objects).
	/// @return the body's Box2D shape count.
	inline int SpawnObject(Entity& entity, const BenchObject& object, BenchShape shape, float scale, Vec2f position,
		float degrees, Color color, float density, float friction, float restitution)
	{
		bool single = shape == BenchShape::Circle || shape == BenchShape::Box;
		entity = Entity::CreateSprite(shape == BenchShape::Circle ? "circle.png_0_0" : "square.png_0_0");
		auto* transform = entity.Get<Transform>();
		transform->SetPosition(position.x, position.y, 0);
		transform->SetRotation(degrees);
		if (single)
		{
			transform->SetScale(kSingleSize * scale, kSingleSize * scale);
		}
		else
		{
			Vec2f min, max;
			ObjectBounds(object, min, max);
			transform->SetScale((max.x - min.x) * scale, (max.y - min.y) * scale);
		}
		entity.Get<SpriteRender>()->color = color;

		auto* body = entity.AddGet<DynamicBody>(position);
		body->userData.entityId = entity.GetId();
		int shapes = AddObjectColliders(body, object, shape, scale, density, friction, restitution);
		if (degrees != 0.f)
		{
			body->UpdateTransform(Vec3f(position.x, position.y, 0), degrees);
		}
		return shapes;
	}

	inline Color PaletteColor(size_t i)
	{
		static const Color palette[7] = {
			Color(230, 200, 120, 255), Color(220, 140, 160, 255),
			Color(150, 210, 210, 255), Color(200, 220, 140, 255),
			Color(170, 160, 230, 255), Color(210, 170, 130, 255),
			Color(160, 160, 160, 255) };
		return palette[i % 7];
	}

	//
	// 1) Interactive bench
	//

	class BenchSystem : public System
	{
	public:
		BenchSystem()
		{
			//Before the PhysicsSystem (99999) so transforms set here are synced this frame
			SetPriority(100000);
		}

		void Start() override
		{
			LOG_INFO("--Physics bench--");
			LOG_INFO("A/D: rotate the bucket | everything else: ImGui window");

			//Size the bucket from the actual visible world area
			Vec2i screen = Window::GetSize();
			Vec3f topLeft = Camera::main->ScreenToWorld(Vec2f(0, 0), Window::GetSize());
			Vec3f bottomRight = Camera::main->ScreenToWorld(Vec2f((float)screen.x, (float)screen.y), Window::GetSize());
			m_bucketCenter = Vec2f((topLeft.x + bottomRight.x) * 0.5f, (topLeft.y + bottomRight.y) * 0.5f);
			float width = (bottomRight.x - topLeft.x) * 0.92f;
			float height = (topLeft.y - bottomRight.y) * 0.92f;

			CreateBucket(width, height, 3.f);

			auto map = Inputs::GetInputMap("bench");
			map->GetInput("Rotate")->signal.Listen(&BenchSystem::OnRotate, this);
		}

		void Update() override
		{
			//Apply world settings from the ImGui thread on the logic thread
			ApplyWorldSettings();

			if (m_rotateDir != 0.f)
			{
				m_bucketAngle += m_rotateDir * 45.f * Time::Delta();
				UpdateBucket();
			}

			if (m_clearQueued)
			{
				m_clearQueued = false;
				ClearShapes();
			}

			//Emission, rate-based; cap the backlog so a frame spike doesn't
			//spawn thousands at once and spiral the framerate down
			m_emitAccumulator += m_rate * Time::Delta();
			if (m_emitAccumulator > 100.f)
			{
				m_emitAccumulator = 100.f;
			}
			Vec3f mouse = Mouse::GetWorldPos();
			while (m_emitAccumulator >= 1.f)
			{
				m_emitAccumulator -= 1.f;
				Emit(Vec2f(mouse.x, mouse.y));
			}

			//Cache the counters here: OnImGui runs on the render thread and
			//must not call into the Box2D world
			b2Counters counters = b2World_GetCounters(Physics::GetB2World());
			m_statBodies = counters.bodyCount;
			m_statShapes = counters.shapeCount;
			m_statContacts = counters.contactCount;
			m_statIslands = counters.islandCount;
		}

		void OnImGui() override
		{
			//Runs on the render thread: only writes plain values read by Update,
			//and queues anything that must touch the world or the registry
			ImGui::Begin("Physics bench");

			ImGui::Text("bodies: %d (emitted: %d) | shapes: %d", m_statBodies, (int)m_emittedCount, m_statShapes);
			ImGui::Text("contacts: %d | islands: %d", m_statContacts, m_statIslands);
			ImGui::Text("%.1f fps (%.2f ms)", ImGui::GetIO().Framerate, 1000.f / ImGui::GetIO().Framerate);

			ImGui::SeparatorText("Emitter");
			ImGui::SliderFloat("rate (bodies/s)", &m_rate, 0.f, 1000.f);
			ImGui::RadioButton("circle", &m_emitShape, (int)BenchShape::Circle);
			ImGui::SameLine();
			ImGui::RadioButton("box", &m_emitShape, (int)BenchShape::Box);
			ImGui::SameLine();
			ImGui::RadioButton("hulls", &m_emitShape, (int)BenchShape::Hulls);
			ImGui::SameLine();
			ImGui::RadioButton("6 boxes", &m_emitShape, (int)BenchShape::Boxes);
			ImGui::SameLine();
			ImGui::RadioButton("polygon2D", &m_emitShape, (int)BenchShape::Polygon2D);
			ImGui::SameLine();
			ImGui::RadioButton("hull2D", &m_emitShape, (int)BenchShape::Hull2D);
			if (ImGui::Button("clear emitted bodies"))
			{
				m_clearQueued = true;
			}

			ImGui::SeparatorText("New bodies (not retroactive)");
			ImGui::SliderFloat("size", &m_size, 0.2f, 5.f);
			ImGui::SliderFloat("density", &m_density, 0.1f, 10.f);
			ImGui::SliderFloat("friction", &m_friction, 0.f, 1.f);
			ImGui::SliderFloat("restitution", &m_restitution, 0.f, 1.f);
			ImGui::SliderFloat("gravity scale", &m_gravityScale, -2.f, 2.f);
			ImGui::SliderFloat("linear damping", &m_linearDamping, 0.f, 5.f);
			ImGui::Checkbox("fixed rotation", &m_fixedRotation);
			ImGui::SameLine();
			ImGui::Checkbox("bullet (CCD)", &m_bullet);

			ImGui::SeparatorText("World");
			ImGui::SliderFloat("gravity y", &m_gravityY, -200.f, 50.f);
			ImGui::SliderInt("sub-steps", &m_subSteps, 1, 16);
			ImGui::Checkbox("sleeping", &m_sleeping);
			ImGui::SameLine();
			ImGui::Checkbox("continuous collision", &m_continuous);

			ImGui::End();
		}

		int GetUsedMethod() override
		{
			return System::Method::Updt | System::Method::ImGui;
		}

	private:

		struct BucketPart
		{
			Entity entity;
			Vec2f offset;
		};

		//Counter-clockwise rotation, matching the engine convention
		static Vec2f Rotate(Vec2f v, float degrees)
		{
			float radians = Math::Radians(degrees);
			float c = cosf(radians);
			float s = sinf(radians);
			return Vec2f(c * v.x - s * v.y, s * v.x + c * v.y);
		}

		void CreateBucket(float width, float height, float thickness)
		{
			//Floor and two walls, open at the top
			Vec2f offsets[3] = {
				Vec2f(0, -height * 0.5f + thickness * 0.5f),
				Vec2f(-width * 0.5f + thickness * 0.5f, 0),
				Vec2f(width * 0.5f - thickness * 0.5f, 0) };
			Vec2f sizes[3] = {
				Vec2f(width, thickness),
				Vec2f(thickness, height),
				Vec2f(thickness, height) };

			for (int i = 0; i < 3; i++)
			{
				Entity entity = Entity::CreateSprite("square.png_0_0");
				entity.Get<Transform>()->SetScale(sizes[i]);
				entity.Get<SpriteRender>()->color = Color(120, 120, 135, 255);

				//Kinematic: rotating the bucket goes through the Transform,
				//the PhysicsSystem gives the body the velocity to match each step
				auto* body = entity.AddGet<KinematicBody>();
				body->userData.entityId = entity.GetId();
				body->AddCollider(makesptr<Box2D>(sizes[i].x, sizes[i].y));

				m_bucket[i] = BucketPart{ entity, offsets[i] };
			}
			UpdateBucket();
		}

		void UpdateBucket()
		{
			for (auto& part : m_bucket)
			{
				Vec2f position = m_bucketCenter + Rotate(part.offset, m_bucketAngle);
				auto* transform = part.entity.Get<Transform>();
				transform->SetPosition(position.x, position.y, 0);
				transform->SetRotation(m_bucketAngle);
			}
		}

		void Emit(Vec2f position)
		{
			//Tiny jitter so same-frame spawns don't overlap on the exact same point
			position.x += Random::Range(-0.2f, 0.2f);
			position.y += Random::Range(-0.2f, 0.2f);

			//Objects are ~24 px: size 1 makes them ~1 world unit, like the circle and box
			const auto& objects = Objects();
			const BenchObject& object = objects[m_emittedCount % objects.size()];
			float scale = m_size / kSingleSize;

			Entity entity;
			SpawnObject(entity, object, (BenchShape)m_emitShape, scale, position, 0.f, PaletteColor(m_emittedCount),
				m_density, m_friction, m_restitution);

			auto* body = entity.Get<DynamicBody>();
			body->SetGravityScale(m_gravityScale);
			body->SetLinearDamping(m_linearDamping);
			body->SetFixedRotation(m_fixedRotation);
			if (m_bullet)
			{
				b2Body_SetBullet(body->GetB2Body(), true);
			}

			m_shapes.emplace_back(entity);
			m_emittedCount++;
		}

		void ClearShapes()
		{
			for (auto& entity : m_shapes)
			{
				entity.Destroy();
			}
			m_shapes.clear();
			m_emittedCount = 0;
			LOG_INFO("Cleared, body count: {0}", Physics::GetBodyCount());
		}

		void ApplyWorldSettings()
		{
			if (m_gravityY != m_appliedGravityY)
			{
				m_appliedGravityY = m_gravityY;
				Physics::SetGravity(Vec2f(0, m_gravityY));
			}
			if (m_subSteps != Physics::GetSubStepCount())
			{
				Physics::SetSubStepCount(m_subSteps);
			}
			if (m_sleeping != m_appliedSleeping)
			{
				m_appliedSleeping = m_sleeping;
				b2World_EnableSleeping(Physics::GetB2World(), m_sleeping);
			}
			if (m_continuous != m_appliedContinuous)
			{
				m_appliedContinuous = m_continuous;
				b2World_EnableContinuous(Physics::GetB2World(), m_continuous);
			}
		}

		void OnRotate(InputSignal* signal)
		{
			m_rotateDir = signal->GetVec2f().x;
		}

	private:
		BucketPart m_bucket[3];
		std::vector<Entity> m_shapes;
		Vec2f m_bucketCenter = Vec2f(0, 0);
		float m_bucketAngle = 0.f;
		float m_rotateDir = 0.f;
		float m_emitAccumulator = 0.f;
		size_t m_emittedCount = 0;
		bool m_clearQueued = false;
		int m_statBodies = 0;
		int m_statShapes = 0;
		int m_statContacts = 0;
		int m_statIslands = 0;

		//Emitter settings (written by the ImGui thread, read here; plain
		//values only, torn reads are harmless for a bench)
		float m_rate = 50.f;
		int m_emitShape = (int)BenchShape::Circle;
		float m_size = 1.f;
		float m_density = 1.f;
		float m_friction = 0.6f;
		float m_restitution = 0.f;
		float m_gravityScale = 1.f;
		float m_linearDamping = 0.f;
		bool m_fixedRotation = false;
		bool m_bullet = false;

		//World settings, applied on the logic thread in Update
		float m_gravityY = -40.f;
		float m_appliedGravityY = 0.f;
		int m_subSteps = 4;
		bool m_sleeping = true;
		bool m_appliedSleeping = true;
		bool m_continuous = true;
		bool m_appliedContinuous = true;
	};

	//
	// 2) Scripted, logged run
	//

	struct RunSettings
	{
		int count = 1000;
		BenchShape shape = BenchShape::Hulls;
		float seconds = 10.f;
	};

	/// @brief avg / p50 / p95 / peak of a sample list.
	struct RunStats
	{
		float avg = 0.f, p50 = 0.f, p95 = 0.f, peak = 0.f, sum = 0.f;
		size_t count = 0;

		static RunStats Of(std::vector<float> samples)
		{
			RunStats s;
			s.count = samples.size();
			if (samples.empty())
				return s;
			std::sort(samples.begin(), samples.end());
			for (float v : samples)
				s.sum += v;
			s.avg = s.sum / (float)samples.size();
			s.p50 = samples[samples.size() / 2];
			s.p95 = samples[std::min(samples.size() - 1, (size_t)(samples.size() * 0.95f))];
			s.peak = samples.back();
			return s;
		}
	};

	class RunSystem : public System
	{
	public:
		RunSystem(RunSettings settings) : m_settings(settings)
		{
			//After the PhysicsSystem (99999): FixedUpdate reads the step it just took
			SetPriority(99998);
		}

		void Start() override
		{
			b2WorldId world = Physics::GetB2World();

			//girlfriend's sandbox, as in bench2: floor, two walls, a shelf (center x, y, width, height)
			const float blocks[4][4] = { {0, -165, 620, 20}, {-305, 10, 12, 340}, {305, 10, 12, 340}, {-120, -60, 90, 6} };
			for (auto& b : blocks)
			{
				Entity entity = Entity::CreateSprite("square.png_0_0");
				auto* transform = entity.Get<Transform>();
				transform->SetPosition(b[0], b[1], 0);
				transform->SetScale(b[2], b[3]);
				entity.Get<SpriteRender>()->color = Color(120, 120, 135, 255);
				auto* body = entity.AddGet<StaticBody>(Vec2f(b[0], b[1]));
				body->userData.entityId = entity.GetId();
				body->AddCollider(makesptr<Box2D>(b[2], b[3]));
			}

			//Same draws, same order as bench2: object, x, y, angle
			const auto& objects = Objects();
			std::mt19937 rng(1234);
			std::uniform_real_distribution<float> rx(-280, 280), ry(60, 320), ra(0, 6.2831853f);
			std::uniform_int_distribution<int> rt(0, (int)objects.size() - 1);
			for (int i = 0; i < m_settings.count; i++)
			{
				int type = rt(rng);
				float x = rx(rng);
				float y = ry(rng);
				float angle = ra(rng);
				const BenchObject& o = objects[(size_t)type];
				Entity entity;
				m_shapeCount += SpawnObject(entity, o, m_settings.shape, 1.f, Vec2f(x, y), Math::Degrees(angle),
					PaletteColor((size_t)type), o.density, o.friction, o.restitution);
				m_bodies.push_back(entity);
			}

			float dt = Physics::GetStepTime() * Time::GetTimeScale();
			m_stepTarget = std::max(1, (int)std::lround(m_settings.seconds / dt));
			m_stepMs.reserve((size_t)m_stepTarget);

			Systems::SetProfilingEnabled(true);
			if (!Systems::IsProfilingEnabled())
			{
				LOG_WARN("PhysicsBench run: Systems profiler is off (Distrib?): only the Box2D rows will be logged");
			}
			LOG_INFO("PhysicsBench run: n={} shapes={} mode={} dt={:.4f} sub={} for {:.1f} s ({} steps)...",
				m_settings.count, m_shapeCount, ShapeName(m_settings.shape), dt, Physics::GetSubStepCount(),
				m_settings.seconds, m_stepTarget);
			//Each world step, right after it (the PhysicsSystem steps in its Update)
			Physics::GetStepSignal()->Listen(&RunSystem::OnStep, this);
			m_clock.Restart();
		}

		void OnStep(float)
		{
			if (m_done)
				return;
			if (m_steps >= m_stepTarget)
			{
				//Extra steps in the last frame: that frame's engine numbers are dropped
				m_frameExtraSteps++;
				return;
			}
			float ms = b2World_GetProfile(Physics::GetB2World()).step;
			m_stepMs.push_back(ms);
			m_frameB2Ms += ms;
			m_frameSteps++;
			m_steps++;

			//Awake bodies as the pile settles (#33): a sleeping pile is what PhysicsSystem's move-event sync saves on
			float dt = Physics::GetStepTime() * Time::GetTimeScale();
			int every = std::max(1, (int)std::lround(kAwakeLogSeconds / dt));
			if (m_steps % every == 0)
			{
				LOG_INFO("  t={:.0f} s: awake={} of {} bodies ({} fell out of the sandbox, removed)",
					m_steps * dt, b2World_GetAwakeBodyCount(Physics::GetB2World()), m_bodies.size(), m_removed);
			}
		}

		void LateUpdate() override
		{
			RemoveFallen();
			if (m_done)
				return;

			//The frame is over: PhysicsSystem::Update (steps, snapshot, sync) is in the profiler
			for (auto& profile : Systems::GetProfiles())
			{
				if (profile.name.find("PhysicsSystem") == std::string::npos)
					continue;
				if (m_frameExtraSteps == 0)
				{
					m_systemMs.push_back(profile.updateMs);
					m_aroundMs.push_back(std::max(0.f, profile.updateMs - m_frameB2Ms));
					//Split by whether the frame stepped: a frame with no step only interpolates
					if (m_frameSteps > 0)
						m_stepFrameMs += profile.updateMs;
					else
						m_interpMs.push_back(profile.updateMs);
				}
				break;
			}
			m_frameSteps = 0;
			m_frameExtraSteps = 0;
			m_frameB2Ms = 0.f;
			m_frames++;

			if (m_steps >= m_stepTarget)
			{
				m_done = true;
				Report();
				Systems::SetProfilingEnabled(false);
			}
		}

		int GetUsedMethod() override
		{
			return System::Method::LateUpdt;
		}

	private:
		/// @brief Destroy the bodies that left the sandbox. The sandbox holds about half of 1000 objects: the rest
		/// spills over the walls (they end at y 180, spawns go up to 320) and would fall forever at the max speed,
		/// awake, so the pile could never be all asleep (#33).
		void RemoveFallen()
		{
			for (size_t i = m_bodies.size(); i-- > 0;)
			{
				DynamicBody* body = m_bodies[i].Get<DynamicBody>();
				if (body == nullptr || b2Body_GetPosition(body->GetB2Body()).y >= kKillY)
					continue;
				m_bodies[i].Destroy();
				m_bodies[i] = m_bodies.back();
				m_bodies.pop_back();
				m_removed++;
			}
		}

		void Report()
		{
			b2WorldId world = Physics::GetB2World();
			float real = m_clock.GetElapsed();
			float dt = Physics::GetStepTime() * Time::GetTimeScale();
			float simSeconds = m_steps * dt;
			b2Counters counters = b2World_GetCounters(world);
			int awake = b2World_GetAwakeBodyCount(world);

			RunStats step = RunStats::Of(m_stepMs);
			RunStats system = RunStats::Of(m_systemMs);
			RunStats around = RunStats::Of(m_aroundMs);

			LOG_INFO("PhysicsBench run: n={} shapes={} mode={} dt={:.4f} sub={} steps={} frames={}",
				m_settings.count, m_shapeCount, ShapeName(m_settings.shape), dt, Physics::GetSubStepCount(),
				m_steps, m_frames);
			LOG_INFO("  box2d step (ms/step):      avg {:.3f}, p50 {:.3f}, p95 {:.3f}, peak {:.3f}",
				step.avg, step.p50, step.p95, step.peak);
			if (system.count > 0)
			{
				LOG_INFO("  physics system (ms/frame): avg {:.3f}, p95 {:.3f}, peak {:.3f} ({} frames)",
					system.avg, system.p95, system.peak, system.count);
				LOG_INFO("  around box2d (ms/frame):   avg {:.3f}, p95 {:.3f}, peak {:.3f}",
					around.avg, around.p95, around.peak);
				//Engine cost of one simulated second: every frame's steps, snapshots and sync
				//(the last frame, with extra steps past the target, is left out)
				//That sum moves with the frame rate (every frame interpolates), so it is split:
				//frames that stepped (steps, snapshot, sync, one interpolation) and frames that
				//only interpolated, whose per-frame cost is then scaled to 60 fps
				float engineMs = system.sum / simSeconds;
				float realFps = m_frames / std::max(0.001f, (float)m_clock.GetElapsed());
				RunStats interp = RunStats::Of(m_interpMs);
				float stepFramesMs = m_stepFrameMs / simSeconds;
				float interpRawMs = interp.sum / simSeconds;
				float interp60Ms = interp.count > 0 ? interp.avg * 60.f : 0.f;
				LOG_INFO("  per sim-second: box2d {:.1f} ms, engine path {:.1f} ms (raw, at {:.0f} fps: depends on fps)",
					step.sum / simSeconds, engineMs, realFps);
				LOG_INFO("    = step frames {:.1f} ms + interpolation-only frames {:.1f} ms ({} frames, {:.4f} ms/frame)",
					stepFramesMs, interpRawMs, interp.count, interp.avg);
				LOG_INFO("  per sim-second at 60 fps: engine path {:.1f} ms (step frames {:.1f} + interpolation {:.1f}: compare this one)",
					stepFramesMs + interp60Ms, stepFramesMs, interp60Ms);
			}
			else
			{
				LOG_INFO("  engine rows: n/a (Systems profiler off)");
				LOG_INFO("  per sim-second: box2d {:.1f} ms", step.sum / simSeconds);
			}
			LOG_INFO("  end: bodies={} ({} fell out of the sandbox, removed) contacts={} awake={} | real {:.2f} s for {:.1f} s simulated ({:.1f} steps/s, {:.1f} fps)",
				m_bodies.size(), m_removed, counters.contactCount, awake, real, simSeconds, m_steps / real, m_frames / real);
		}

		static constexpr float kKillY = -400.f;			//below the floor (top at -155): out of the sandbox
		static constexpr float kAwakeLogSeconds = 2.f;	//simulated seconds between awake= lines

		RunSettings m_settings;
		std::vector<Entity> m_bodies;		//the emitted bodies still in the world
		int m_removed = 0;					//emitted bodies that fell out of the sandbox and were destroyed
		int m_shapeCount = 0;
		int m_stepTarget = 1;
		int m_steps = 0;
		int m_frames = 0;
		bool m_done = false;
		Clock m_clock;

		//Per frame, reset in LateUpdate
		int m_frameSteps = 0;
		int m_frameExtraSteps = 0;
		float m_frameB2Ms = 0.f;

		std::vector<float> m_stepMs;		//b2World_Step, per step
		std::vector<float> m_systemMs;		//PhysicsSystem::Update, per frame (its steps, snapshots, sync)
		std::vector<float> m_aroundMs;		//the same minus b2World_Step: snapshots and sync
		std::vector<float> m_interpMs;		//PhysicsSystem::Update in frames with no step (interpolation only)
		float m_stepFrameMs = 0.f;			//PhysicsSystem::Update summed over frames with a step
	};
}

using PhysicsBenchShape = PhysicsBenchImpl::BenchShape;

/// @brief Interactive bench: emitter at the cursor, ImGui window.
inline void PhysicsBench()
{
	using namespace SandCastle;

	Engine::Init();

	auto map = Inputs::CreateInputMap("bench");
	auto rotate = map->CreateDirectionalInput("Rotate");
	std::vector<DirectionalButton> buttons;
	buttons.emplace_back(DirectionalButton(Button(Key::Scancode::A), Vec2f(1.f, 0)));
	buttons.emplace_back(DirectionalButton(Button(Key::Scancode::D), Vec2f(-1.f, 0)));
	rotate->BindButtons(buttons);

	Systems::Push<PhysicsBenchImpl::BenchSystem>();

	Engine::Launch();
}

/// @brief Scripted, logged run of girlfriend's burn pile (see the comment at the top).
/// @param count Bodies, all spawned at once (100 / 1000 / 2000).
/// @param shape What each body is made of.
/// @param seconds Simulated time to run, in physics steps.
/// @param physicsStep Physics step in seconds (1/60 = 60 Hz); 0 keeps the engine's
/// (EngineSettings physics_step_hz, 60 Hz). Before #24 it was Systems' fixed step (100 Hz by default).
/// @param subSteps Box2D solver sub-steps per step.
inline void PhysicsBenchRun(int count = 1000, PhysicsBenchShape shape = PhysicsBenchShape::Hulls,
	float seconds = 10.f, float physicsStep = 0.f, int subSteps = 4)
{
	using namespace SandCastle;

	//girlfriend's world: 32 px per meter (before the world exists), gravity -420, max speed 3000
	b2SetLengthUnitsPerMeter(32.f);
	Engine::Init();
	if (physicsStep > 0.f)
	{
		Physics::SetStepRate(1.f / physicsStep);
	}
	Physics::SetGravity(Vec2f(0, -420.f));
	Physics::SetSubStepCount(subSteps);
	b2World_SetMaximumLinearSpeed(Physics::GetB2World(), 3000.f);

	//The sandbox is ~620 x 520 px around (0, 80)
	Camera::main->zoom = 1.f / 700.f;
	Camera::main->SetPosition(0, 80, -1);

	PhysicsBenchImpl::RunSettings settings;
	settings.count = count;
	settings.shape = shape;
	settings.seconds = seconds;
	Systems::Push<PhysicsBenchImpl::RunSystem>(settings);

	Engine::Launch();
}
