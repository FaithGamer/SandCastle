#pragma once

#include <SandCastle/SandCastle.h>

// Item #41 (girlfriend's four requests). A window opens with two squares, then closes by itself
// after a few frames once the checks have run (see logfile.txt for PASS/FAIL):
// - left, RED: a quad on Renderer2D::GetWhiteTextureId() tinted red (was black: the white texture had GL id 0).
// - right, GREEN: a quad whose colour comes only from a `uniform float uRgb[3]` set with
//   Material::SetFloatArray (was black: float arrays were never uploaded), times batch slot 0 (the white texture).
// Systems::Get on a pending or missing system, and HasSystem on a system with no hooks, are checked headlessly.
// The SpriteExport KeepData fix has no test here (its writer is internal to the ImGui tool).

namespace SmallFixesTests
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

	// A system with no hooks at all: it lives only in Systems' m_allSystems.
	struct BareSys : public SandCastle::System
	{
		static inline int starts = 0;
		static inline int removes = 0;
		static inline int alive = 0;
		BareSys() { alive++; }
		~BareSys() { alive--; }
		int GetUsedMethod() override { return 0; }
		void Start() override { starts++; }
		void OnRemove() override { removes++; }
	};
	struct NeverPushedSys : public SandCastle::System
	{
		int GetUsedMethod() override { return 0; }
	};

	struct CheckerSys : public SandCastle::System
	{
		int frame = 0;
		BareSys* first = nullptr;
		LayerID layer = 0;
		SandCastle::MaterialID arrayMat = 0;

		int GetUsedMethod() override { return Updt; }

		void PushSquare(float x, GLuint texture, SandCastle::MaterialID material, SandCastle::Color color)
		{
			using namespace SandCastle;
			QuadRenderData q;
			q.type = 1;
			q.pos = Vec3f(x, 0.f, 0.f);
			q.orgX = 0.f;
			q.orgY = 0.f;
			q.uvs = Vec4f(0.f, 0.f, 1.f, 1.f);
			q.size = Vec2f(2.f, 2.f);
			q.rotation = 0.f;
			q.textureID = texture;
			q.layerID = layer;
			q.materialID = material;
			q.color = color;
			Renderer2D::Instance()->PushQuad(std::move(q));
		}

		void Update() override
		{
			using namespace SandCastle;
			frame++;
			GLuint white = Renderer2D::GetWhiteTextureId();
			PushSquare(-2.f, white, Renderer2D::GetDefaultQuadMaterial()->GetID(), Color(255, 0, 0, 255));
			PushSquare(2.f, white, arrayMat, Color(255, 255, 255, 255));

			if (frame == 1)
			{
				Check(white != 0, "the white texture is a real GL texture (id != 0)");
				Check(Systems::HasSystem<BareSys>(), "HasSystem finds a system with no hooks");
				Check(Systems::Get<BareSys>() == first, "Get returns the integrated bare system");
				Check(BareSys::starts == 1, "the bare system started once");
				// A duplicate Push is now caught for a bare system too: the copy is deleted, not started.
				Systems::Push<BareSys>();
			}
			else if (frame == 2)
			{
				Check(BareSys::starts == 1, "a duplicate Push of a bare system isn't started");
				Check(BareSys::alive == 1, "a duplicate Push of a bare system is deleted");
				Check(Systems::Get<BareSys>() == first, "Get still returns the first bare system");
				Systems::Remove<BareSys>();
			}
			else if (frame == 3)
			{
				Check(!Systems::HasSystem<BareSys>(), "Remove<T> removes a bare system");
				Check(BareSys::removes == 1 && BareSys::alive == 0, "a removed bare system gets OnRemove and is deleted");
				Check(Systems::Get<BareSys>() == nullptr, "Get on a removed system returns nullptr (logs an error)");
			}
			else if (frame == 120)
			{
				LOG_INFO("--Small fixes test suite: {0} passed, {1} failed--", passed, failed);
				Engine::Stop();
			}
		}
	};
}

inline void SmallFixesTest()
{
	using namespace SandCastle;
	using namespace SmallFixesTests;

	Engine::Init();
	LOG_INFO("--Small fixes test suite (#41)--");

	// Systems::Get on a pending system (pushed, not integrated before the first frame) finds it.
	BareSys* bare = Systems::Push<BareSys>();
	Check(Systems::Get<BareSys>() == bare, "Get finds a pending system");
	Check(!Systems::HasSystem<BareSys>(), "HasSystem is false while the system is pending");
	// Get on a system never pushed: nullptr (and an error in the log), never a read past the map.
	Check(Systems::Get<NeverPushedSys>() == nullptr, "Get on a missing system returns nullptr (logs an error)");

	CheckerSys* checker = Systems::Push<CheckerSys>();
	checker->first = bare;
	checker->layer = Renderer2D::AddLayer("small_fixes");
	Material* mat = Renderer2D::CreateMaterial(Assets::Get<Shader>("float_array.shader"));
	Check(mat->SetFloatArray("uRgb", { 0.f, 1.f, 0.f }), "SetFloatArray accepts a float array uniform");
	checker->arrayMat = mat->GetID();

	Engine::Launch();
}
