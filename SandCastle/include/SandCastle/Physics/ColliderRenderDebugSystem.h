#pragma once

#include "SandCastle/ECS/System.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Render/Color.h"
#include <box2d/box2d.h>
#include <vector>

namespace SandCastle
{
	/// @brief Debug system that draws every collider in the Box2D world: Box2D's own debug draw
	/// (b2World_Draw), each line pushed as a thin colored quad on the "DebugLayer", every frame.
	/// Push it with Physics::DrawColliders(true) (or Systems::Push<ColliderRenderDebugSystem>()).
	/// Shapes only by default; GetOptions() turns on bounds, contacts, joints, islands, mass...
	/// It shows the bodies where the last physics step left them: a DynamicBody's sprite is
	/// interpolated, so it may trail its outline by up to one step.
	class ColliderRenderDebugSystem : public System
	{
	public:
		/// @brief One line of the drawing, in world units.
		struct Line
		{
			Vec2f from;
			Vec2f to;
			Color color;
		};

		ColliderRenderDebugSystem();
		void Start() override;
		void Update() override;
		int GetUsedMethod() override;

		/// @brief Draw the world's colliders this frame (BuildLines, then one quad per line).
		/// By default Update calls it; see UpdateQueueAuto.
		void UpdateQueue();

		/// @brief Set false to call UpdateQueue yourself instead of every Update (to draw only
		/// some frames, or at a moment of your choice). True by default.
		void UpdateQueueAuto(bool updateQueuAuto);

		/// @brief Box2D's debug draw options (drawShapes, drawBounds, drawContacts, drawJoints,
		/// drawMass, drawIslands, useDrawingBounds/drawingBounds...). Its callbacks are this system's:
		/// change the flags, not the functions.
		b2DebugDraw& GetOptions();
		/// @brief Line width in screen pixels (default 1.5), turned into world units from Camera::main.
		void SetLineWidth(float pixels);
		float GetLineWidth() const;

		/// @brief Run Box2D's debug draw into the line list without pushing anything to the renderer
		/// (headless tests, or a custom renderer). Returns the number of lines; GetLines() has them.
		size_t BuildLines();
		const std::vector<Line>& GetLines() const;

	private:
		void AddLine(Vec2f from, Vec2f to, Color color);
		void AddPolygon(const Vec2f* points, int count, Color color);
		void AddCircle(Vec2f center, float radius, Color color);
		/// World units per screen pixel from Camera::main (1 without a camera)
		float UnitsPerPixel() const;

		static void DrawPolygon(const b2Vec2* vertices, int vertexCount, b2HexColor color, void* context);
		static void DrawSolidPolygon(b2Transform transform, const b2Vec2* vertices, int vertexCount, float radius, b2HexColor color, void* context);
		static void DrawCircle(b2Vec2 center, float radius, b2HexColor color, void* context);
		static void DrawSolidCircle(b2Transform transform, float radius, b2HexColor color, void* context);
		static void DrawSolidCapsule(b2Vec2 p1, b2Vec2 p2, float radius, b2HexColor color, void* context);
		static void DrawSegment(b2Vec2 p1, b2Vec2 p2, b2HexColor color, void* context);
		static void DrawPoint(b2Vec2 p, float size, b2HexColor color, void* context);

		bool m_updateQueueAuto;
		uint32_t m_debugLayer;
		float m_lineWidth = 1.5f;
		/// Point size scale for DrawPoint (world units per pixel), set by BuildLines
		float m_unitsPerPixel = 1.f;
		b2DebugDraw m_draw;
		std::vector<Line> m_lines;
	};
}
