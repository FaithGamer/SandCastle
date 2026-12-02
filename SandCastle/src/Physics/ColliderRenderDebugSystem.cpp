#include "pch.h"
#include "SandCastle/Physics/ColliderRenderDebugSystem.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/Render/Renderer2D.h"
#include "SandCastle/Render/Camera.h"
#include "SandCastle/Render/Window.h"
#include "SandCastle/Render/QuadRenderData.h"
#include "SandCastle/Core/Math.h"
#include <cmath>

namespace SandCastle
{
	namespace
	{
		constexpr int circleSegments = 16;

		Color ToColor(b2HexColor color)
		{
			const uint32_t c = (uint32_t)color;
			return Color((unsigned char)((c >> 16) & 0xFF), (unsigned char)((c >> 8) & 0xFF), (unsigned char)(c & 0xFF), 255);
		}

		ColliderRenderDebugSystem* Self(void* context)
		{
			return static_cast<ColliderRenderDebugSystem*>(context);
		}
	}

	ColliderRenderDebugSystem::ColliderRenderDebugSystem() : m_updateQueueAuto(true), m_debugLayer(0)
	{
		SetPriority(-9999);
		m_draw = b2DefaultDebugDraw();
		m_draw.DrawPolygonFcn = DrawPolygon;
		m_draw.DrawSolidPolygonFcn = DrawSolidPolygon;
		m_draw.DrawCircleFcn = DrawCircle;
		m_draw.DrawSolidCircleFcn = DrawSolidCircle;
		m_draw.DrawSolidCapsuleFcn = DrawSolidCapsule;
		m_draw.DrawSegmentFcn = DrawSegment;
		m_draw.DrawPointFcn = DrawPoint;
		m_draw.drawShapes = true;
		m_draw.context = this;
	}

	void ColliderRenderDebugSystem::Start()
	{
		m_debugLayer = Renderer2D::GetLayerId("DebugLayer");
	}

	void ColliderRenderDebugSystem::Update()
	{
		if (!m_updateQueueAuto)
			return;
		UpdateQueue();
	}

	int ColliderRenderDebugSystem::GetUsedMethod()
	{
		return System::Method::Updt;
	}

	void ColliderRenderDebugSystem::UpdateQueue()
	{
		if (BuildLines() == 0)
			return;
		auto renderer = Renderer2D::Instance();
		const GLuint white = Renderer2D::GetWhiteTextureId();
		const float width = m_lineWidth * m_unitsPerPixel;
		for (const Line& line : m_lines)
		{
			const Vec2f delta = line.to - line.from;
			const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y);
			QuadRenderData quad;
			quad.type = 1;
			quad.pos = Vec3f((line.from.x + line.to.x) * 0.5f, (line.from.y + line.to.y) * 0.5f, 0.f);
			quad.orgX = 0.f;
			quad.orgY = 0.f;
			quad.uvs = Vec4f(0.f, 0.f, 1.f, 1.f);
			//Longer by the width, so the corners of an outline meet
			quad.size = Vec2f(length + width, width);
			quad.rotation = length > 0.f ? Math::Degrees(std::atan2(delta.y, delta.x)) : 0.f;
			quad.textureID = white;
			quad.layerID = (LayerID)m_debugLayer;
			quad.materialID = 0;
			quad.color = line.color;
			renderer->PushQuad(std::move(quad));
		}
	}

	void ColliderRenderDebugSystem::UpdateQueueAuto(bool updateQueueAuto)
	{
		m_updateQueueAuto = updateQueueAuto;
	}

	b2DebugDraw& ColliderRenderDebugSystem::GetOptions()
	{
		return m_draw;
	}

	void ColliderRenderDebugSystem::SetLineWidth(float pixels)
	{
		m_lineWidth = pixels > 0.f ? pixels : 1.f;
	}

	float ColliderRenderDebugSystem::GetLineWidth() const
	{
		return m_lineWidth;
	}

	const std::vector<ColliderRenderDebugSystem::Line>& ColliderRenderDebugSystem::GetLines() const
	{
		return m_lines;
	}

	float ColliderRenderDebugSystem::UnitsPerPixel() const
	{
		//Orthographic: one world unit is zoom * reduction * render height pixels (Camera::WorldToScreen)
		Camera* camera = Camera::main;
		if (camera == nullptr)
			return 1.f;
		const float pixelsPerUnit = camera->zoom * camera->GetReduction() * (float)Window::GetSize().y;
		return pixelsPerUnit > 0.f && std::isfinite(pixelsPerUnit) ? 1.f / pixelsPerUnit : 1.f;
	}

	size_t ColliderRenderDebugSystem::BuildLines()
	{
		m_lines.clear();
		//The world, quietly: DrawColliders already reported physics off
		if (!Physics::IsEnabled())
			return 0;
		b2WorldId world = Physics::GetB2World();
		if (B2_IS_NULL(world) || !b2World_IsValid(world))
			return 0;
		m_unitsPerPixel = UnitsPerPixel();
		m_draw.context = this;
		b2World_Draw(world, &m_draw);
		return m_lines.size();
	}

	void ColliderRenderDebugSystem::AddLine(Vec2f from, Vec2f to, Color color)
	{
		m_lines.push_back(Line{ from, to, color });
	}

	void ColliderRenderDebugSystem::AddPolygon(const Vec2f* points, int count, Color color)
	{
		if (count < 2)
			return;
		for (int i = 0; i < count; i++)
		{
			AddLine(points[i], points[(i + 1) % count], color);
		}
	}

	void ColliderRenderDebugSystem::AddCircle(Vec2f center, float radius, Color color)
	{
		Vec2f points[circleSegments];
		for (int i = 0; i < circleSegments; i++)
		{
			const float angle = 2.f * 3.14159265f * (float)i / (float)circleSegments;
			points[i] = Vec2f(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
		}
		AddPolygon(points, circleSegments, color);
	}

	void ColliderRenderDebugSystem::DrawPolygon(const b2Vec2* vertices, int vertexCount, b2HexColor color, void* context)
	{
		Vec2f points[B2_MAX_POLYGON_VERTICES];
		const int count = vertexCount < B2_MAX_POLYGON_VERTICES ? vertexCount : B2_MAX_POLYGON_VERTICES;
		for (int i = 0; i < count; i++)
			points[i] = vertices[i];
		Self(context)->AddPolygon(points, count, ToColor(color));
	}

	void ColliderRenderDebugSystem::DrawSolidPolygon(b2Transform transform, const b2Vec2* vertices, int vertexCount, float radius, b2HexColor color, void* context)
	{
		//The core polygon (a rounded one's corners are drawn sharp)
		(void)radius;
		Vec2f points[B2_MAX_POLYGON_VERTICES];
		const int count = vertexCount < B2_MAX_POLYGON_VERTICES ? vertexCount : B2_MAX_POLYGON_VERTICES;
		for (int i = 0; i < count; i++)
			points[i] = b2TransformPoint(transform, vertices[i]);
		Self(context)->AddPolygon(points, count, ToColor(color));
	}

	void ColliderRenderDebugSystem::DrawCircle(b2Vec2 center, float radius, b2HexColor color, void* context)
	{
		Self(context)->AddCircle(center, radius, ToColor(color));
	}

	void ColliderRenderDebugSystem::DrawSolidCircle(b2Transform transform, float radius, b2HexColor color, void* context)
	{
		auto self = Self(context);
		const Color c = ToColor(color);
		self->AddCircle(transform.p, radius, c);
		//A radius shows the rotation
		self->AddLine(transform.p, b2TransformPoint(transform, b2Vec2{ radius, 0.f }), c);
	}

	void ColliderRenderDebugSystem::DrawSolidCapsule(b2Vec2 p1, b2Vec2 p2, float radius, b2HexColor color, void* context)
	{
		auto self = Self(context);
		const Color c = ToColor(color);
		self->AddCircle(p1, radius, c);
		self->AddCircle(p2, radius, c);
		b2Vec2 axis = b2Sub(p2, p1);
		const float length = b2Length(axis);
		if (length <= 0.f)
			return;
		const b2Vec2 side = b2MulSV(radius / length, b2Vec2{ -axis.y, axis.x });
		self->AddLine(b2Add(p1, side), b2Add(p2, side), c);
		self->AddLine(b2Sub(p1, side), b2Sub(p2, side), c);
	}

	void ColliderRenderDebugSystem::DrawSegment(b2Vec2 p1, b2Vec2 p2, b2HexColor color, void* context)
	{
		Self(context)->AddLine(p1, p2, ToColor(color));
	}

	void ColliderRenderDebugSystem::DrawPoint(b2Vec2 p, float size, b2HexColor color, void* context)
	{
		//A small cross, `size` pixels wide
		auto self = Self(context);
		const Color c = ToColor(color);
		const float half = 0.5f * size * self->m_unitsPerPixel;
		self->AddLine(Vec2f(p.x - half, p.y), Vec2f(p.x + half, p.y), c);
		self->AddLine(Vec2f(p.x, p.y - half), Vec2f(p.x, p.y + half), c);
	}
}
