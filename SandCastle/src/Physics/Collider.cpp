#include "pch.h"
#include "SandCastle/Physics/Collider.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Physics/Body.h"
#include "SandCastle/Core/Math.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace SandCastle
{
	//Same tolerance as Box2D's own world overlap queries (0.1 * linear slop)
	static constexpr float overlapTolerance = 0.0005f;

	b2ShapeProxy GetShapeProxy(b2ShapeId shapeId)
	{
		switch (b2Shape_GetType(shapeId))
		{
		case b2_circleShape:
		{
			b2Circle circle = b2Shape_GetCircle(shapeId);
			return b2MakeProxy(&circle.center, 1, circle.radius);
		}
		case b2_capsuleShape:
		{
			b2Capsule capsule = b2Shape_GetCapsule(shapeId);
			return b2MakeProxy(&capsule.center1, 2, capsule.radius);
		}
		case b2_segmentShape:
		{
			b2Segment segment = b2Shape_GetSegment(shapeId);
			return b2MakeProxy(&segment.point1, 2, 0);
		}
		case b2_chainSegmentShape:
		{
			b2Segment segment = b2Shape_GetChainSegment(shapeId).segment;
			return b2MakeProxy(&segment.point1, 2, 0);
		}
		case b2_polygonShape:
		{
			b2Polygon polygon = b2Shape_GetPolygon(shapeId);
			return b2MakeProxy(polygon.vertices, polygon.count, polygon.radius);
		}
		default:
		{
			LOG_ERROR("GetShapeProxy: unsupported Box2D shape type.");
			b2Vec2 zero{ 0, 0 };
			return b2MakeProxy(&zero, 1, 0);
		}
		}
	}

	bool ShapeOverlapsPoint(b2ShapeId shapeId, Vec2f point)
	{
		//b2Shape_TestPoint compares the GJK distance to exactly zero, which
		//misses points sitting on edges (e.g. the internal seams of a
		//triangulated Polygon2D). Use the same tolerance as overlap queries.
		b2Vec2 center = point;
		b2DistanceInput input;
		input.proxyA = b2MakeProxy(&center, 1, 0);
		input.proxyB = GetShapeProxy(shapeId);
		input.transformA = b2Transform_identity;
		input.transformB = b2Body_GetTransform(b2Shape_GetBody(shapeId));
		input.useRadii = true;

		b2SimplexCache cache = { 0 };
		b2DistanceOutput output = b2ShapeDistance(&input, &cache, nullptr, 0);
		return output.distance < overlapTolerance;
	}

	bool Collider::ProxyOverlap(const b2ShapeProxy& proxy, b2Transform proxyTransform)
	{
		for (auto& shape : m_shapes)
		{
			b2DistanceInput input;
			input.proxyA = proxy;
			input.proxyB = GetShapeProxy(shape);
			input.transformA = proxyTransform;
			input.transformB = b2Body_GetTransform(b2Shape_GetBody(shape));
			input.useRadii = true;

			b2SimplexCache cache = { 0 };
			b2DistanceOutput output = b2ShapeDistance(&input, &cache, nullptr, 0);
			if (output.distance < overlapTolerance)
				return true;
		}
		return false;
	}

	bool Collider::ColliderOverlap(Collider* collider)
	{
		for (auto& shape : collider->m_shapes)
		{
			b2ShapeProxy proxy = GetShapeProxy(shape);
			b2Transform transform = b2Body_GetTransform(b2Shape_GetBody(shape));
			if (ProxyOverlap(proxy, transform))
				return true;
		}
		return false;
	}

	bool Collider::CircleOverlap(Vec2f point, float radius)
	{
		b2Vec2 center = point;
		b2ShapeProxy proxy = b2MakeProxy(&center, 1, radius);
		return ProxyOverlap(proxy, b2Transform_identity);
	}

	bool Collider::PointInside(Vec2f point)
	{
		for (auto& shape : m_shapes)
		{
			if (ShapeOverlapsPoint(shape, point))
				return true;
		}
		return false;
	}

	b2AABB Collider::GetAABB()
	{
		if (m_shapes.empty())
		{
			return b2AABB{ { 0, 0 }, { 0, 0 } };
		}
		b2AABB aabb = b2Shape_GetAABB(m_shapes[0]);
		for (size_t i = 1; i < m_shapes.size(); i++)
		{
			aabb = b2AABB_Union(aabb, b2Shape_GetAABB(m_shapes[i]));
		}
		return aabb;
	}

	void Collider::SetMaterial(float density, float friction, float restitution)
	{
		const bool densityChanged = density != m_density;
		m_density = density;
		m_friction = friction;
		m_restitution = restitution;
		//Attached: change the live shapes too, then the mass once
		bool massChanged = false;
		for (auto& shape : m_shapes)
		{
			if (!b2Shape_IsValid(shape))
				continue;
			if (densityChanged)
			{
				b2Shape_SetDensity(shape, density, false);
				massChanged = true;
			}
			b2Shape_SetFriction(shape, friction);
			b2Shape_SetRestitution(shape, restitution);
		}
		if (massChanged && m_body != nullptr && B2_IS_NON_NULL(m_body->GetB2Body()) && b2Body_IsValid(m_body->GetB2Body()))
		{
			b2Body_ApplyMassFromShapes(m_body->GetB2Body());
		}
	}

	namespace
	{
		//Convex pieces (Hull2D, Polygon2D). Math in doubles: outlines can be in pixels.
		struct Point
		{
			double x;
			double y;
		};

		double Cross(const Point& o, const Point& a, const Point& b)
		{
			return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
		}

		double Distance(const Point& a, const Point& b)
		{
			return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
		}

		/// Turn at b on the path a -> b -> c: 1 left (counter-clockwise), -1 right, 0 straight (within a tolerance
		/// relative to the edges, so it doesn't depend on the units).
		int Turn(const Point& a, const Point& b, const Point& c)
		{
			double cross = Cross(a, b, c);
			double tolerance = 1e-6 * Distance(a, b) * Distance(b, c);
			if (cross > tolerance)
				return 1;
			if (cross < -tolerance)
				return -1;
			return 0;
		}

		std::vector<Point> ToPoints(const std::vector<Vec2f>& points)
		{
			std::vector<Point> out;
			out.reserve(points.size());
			for (auto& p : points)
			{
				out.push_back({ (double)p.x, (double)p.y });
			}
			return out;
		}

		/// Drop repeated consecutive points (the closing one too) and straight corners, in place.
		void CleanOutline(std::vector<Point>& points)
		{
			std::vector<Point> out;
			for (auto& p : points)
			{
				if (out.empty() || p.x != out.back().x || p.y != out.back().y)
					out.push_back(p);
			}
			while (out.size() > 1 && out.front().x == out.back().x && out.front().y == out.back().y)
				out.pop_back();

			//Straight corners, until none is left (dropping one can make its neighbour straight)
			bool removed = true;
			while (removed && out.size() >= 3)
			{
				removed = false;
				for (size_t i = 0; i < out.size() && out.size() >= 3;)
				{
					const Point& prev = out[(i + out.size() - 1) % out.size()];
					const Point& next = out[(i + 1) % out.size()];
					if (Turn(prev, out[i], next) == 0)
					{
						out.erase(out.begin() + i);
						removed = true;
					}
					else
					{
						i++;
					}
				}
			}
			points = out;
		}

		/// True if the (cleaned) outline is convex: every corner turns the same way and the outline goes around once
		/// (a star whose corners all turn the same way goes around twice).
		bool IsConvexOutline(const std::vector<Point>& points)
		{
			size_t n = points.size();
			if (n < 3)
				return false;
			int sign = 0;
			double turning = 0;
			for (size_t i = 0; i < n; i++)
			{
				const Point& a = points[(i + n - 1) % n];
				const Point& b = points[i];
				const Point& c = points[(i + 1) % n];
				int turn = Turn(a, b, c);
				if (turn != 0)
				{
					if (sign != 0 && turn != sign)
						return false;
					sign = turn;
				}
				double ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y;
				turning += std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
			}
			return sign != 0 && std::abs(turning) < 3.0 * B2_PI;
		}

		/// Convex hull of a point set (Andrew's monotone chain), counter-clockwise, no straight corners.
		std::vector<Point> ConvexHull(std::vector<Point> points)
		{
			std::sort(points.begin(), points.end(), [](const Point& a, const Point& b)
				{
					return a.x < b.x || (a.x == b.x && a.y < b.y);
				});
			points.erase(std::unique(points.begin(), points.end(), [](const Point& a, const Point& b)
				{
					return a.x == b.x && a.y == b.y;
				}), points.end());
			if (points.size() < 3)
				return points;

			std::vector<Point> hull(points.size() * 2);
			size_t k = 0;
			//Lower hull, then upper hull
			for (size_t i = 0; i < points.size(); i++)
			{
				while (k >= 2 && Turn(hull[k - 2], hull[k - 1], points[i]) <= 0)
					k--;
				hull[k++] = points[i];
			}
			for (size_t i = points.size() - 1, lower = k + 1; i > 0; i--)
			{
				while (k >= lower && Turn(hull[k - 2], hull[k - 1], points[i - 1]) <= 0)
					k--;
				hull[k++] = points[i - 1];
			}
			hull.resize(k - 1); //the last point is the first again
			return hull;
		}

		/// Box2D hull of a convex piece of at most B2_MAX_POLYGON_VERTICES points. Empty (count 0) if Box2D
		/// finds it degenerate (too thin or too small once close points are welded).
		b2Hull MakeHull(const std::vector<Point>& piece)
		{
			b2Vec2 points[B2_MAX_POLYGON_VERTICES];
			int count = (int)std::min(piece.size(), (size_t)B2_MAX_POLYGON_VERTICES);
			for (int i = 0; i < count; i++)
			{
				points[i] = b2Vec2{ (float)piece[i].x, (float)piece[i].y };
			}
			return b2ComputeHull(points, count);
		}

		/// Cut a convex counter-clockwise outline into as few pieces of at most B2_MAX_POLYGON_VERTICES corners as
		/// fit (ceil((n - 2) / 6)): caps of 8 consecutive corners are cut off round the outline, the rest is the last
		/// piece. Adds each piece's Box2D hull to `out`.
		/// @return how many pieces Box2D found degenerate (skipped).
		int AddConvexPieces(const std::vector<Point>& outline, std::vector<b2Hull>& out)
		{
			const size_t maxCorners = B2_MAX_POLYGON_VERTICES;
			int degenerate = 0;
			auto add = [&](const std::vector<Point>& piece)
				{
					b2Hull hull = MakeHull(piece);
					if (hull.count < 3)
						degenerate++;
					else
						out.push_back(hull);
				};

			std::vector<Point> ring = outline;
			size_t start = 0;
			while (ring.size() > maxCorners)
			{
				size_t n = ring.size();
				std::vector<Point> cap;
				for (size_t i = 0; i < maxCorners; i++)
					cap.push_back(ring[(start + i) % n]);
				add(cap);

				//Keep the cap's two ends, drop the corners between them; the next cap starts at its far end
				std::vector<Point> rest;
				size_t next = 0;
				for (size_t j = 0; j < n; j++)
				{
					size_t along = (j + n - start) % n;
					if (along >= 1 && along < maxCorners - 1)
						continue;
					if (along == maxCorners - 1)
						next = rest.size();
					rest.push_back(ring[j]);
				}
				ring = std::move(rest);
				start = next;
			}
			add(ring);
			return degenerate;
		}

		/// Corners of a piece that aren't straight: what Box2D keeps of it.
		size_t CornerCount(const std::vector<uint32_t>& piece, const std::vector<Point>& points)
		{
			size_t n = piece.size();
			size_t corners = 0;
			for (size_t i = 0; i < n; i++)
			{
				if (Turn(points[piece[(i + n - 1) % n]], points[piece[i]], points[piece[(i + 1) % n]]) != 0)
					corners++;
			}
			return corners;
		}

		/// Hertel-Mehlhorn: merge the triangles of a polygon into convex pieces, dropping each shared edge whose two
		/// ends stay convex once the pieces on both sides are joined, while the piece keeps at most
		/// B2_MAX_POLYGON_VERTICES corners. Pieces are lists of indices into `points`, counter-clockwise.
		std::vector<std::vector<uint32_t>> MergeTriangles(const std::vector<uint32_t>& triangles,
			const std::vector<Point>& points)
		{
			std::vector<std::vector<uint32_t>> pieces;
			for (size_t i = 0; i + 2 < triangles.size(); i += 3)
			{
				uint32_t a = triangles[i], b = triangles[i + 1], c = triangles[i + 2];
				double area = Cross(points[a], points[b], points[c]);
				if (area == 0)
					continue;
				if (area > 0)
					pieces.push_back({ a, b, c });
				else
					pieces.push_back({ a, c, b });
			}

			auto edgeKey = [](uint32_t from, uint32_t to)
				{
					return ((uint64_t)from << 32) | to;
				};
			//Directed edge -> the piece holding it. A shared edge runs one way in each of its two pieces.
			std::unordered_map<uint64_t, size_t> edges;
			for (size_t p = 0; p < pieces.size(); p++)
			{
				for (size_t k = 0; k < pieces[p].size(); k++)
					edges[edgeKey(pieces[p][k], pieces[p][(k + 1) % pieces[p].size()])] = p;
			}

			//The shared edges (diagonals), longest first: dropping long ones first tends to leave fewer pieces.
			//One pass is enough: a rejected diagonal stays rejected (merging only widens corners and adds them).
			std::vector<std::pair<uint32_t, uint32_t>> diagonals;
			for (auto& [key, piece] : edges)
			{
				uint32_t from = (uint32_t)(key >> 32), to = (uint32_t)key;
				if (from < to && edges.count(edgeKey(to, from)))
					diagonals.emplace_back(from, to);
			}
			auto lengthOf = [&](const std::pair<uint32_t, uint32_t>& d)
				{
					return Distance(points[d.first], points[d.second]);
				};
			std::sort(diagonals.begin(), diagonals.end(), [&](const auto& d1, const auto& d2)
				{
					double l1 = lengthOf(d1), l2 = lengthOf(d2);
					return l1 > l2 || (l1 == l2 && d1 < d2); //ties: same result on every run
				});

			for (auto& [u, v] : diagonals)
			{
				//a holds u -> v, b holds v -> u
				size_t p = edges.at(edgeKey(u, v));
				size_t q = edges.at(edgeKey(v, u));
				if (p == q)
					continue;
				auto& a = pieces[p];
				auto& b = pieces[q];
				size_t na = a.size(), nb = b.size();
				size_t ka = 0, kb = 0;
				while (ka < na && !(a[ka] == u && a[(ka + 1) % na] == v))
					ka++;
				while (kb < nb && !(b[kb] == v && b[(kb + 1) % nb] == u))
					kb++;
				if (ka == na || kb == nb)
					continue;

				//Joined: a from v round to u, then b from past u round to before v
				std::vector<uint32_t> joined;
				joined.reserve(na + nb - 2);
				for (size_t i = 0; i < na; i++)
					joined.push_back(a[(ka + 1 + i) % na]);
				for (size_t i = 2; i < nb; i++)
					joined.push_back(b[(kb + i) % nb]);

				//Only the corners at u (end of a's run) and v (first) change: both must stay convex or straight
				size_t nj = joined.size();
				size_t iu = na - 1;
				if (Turn(points[joined[iu - 1]], points[joined[iu]], points[joined[iu + 1]]) < 0
					|| Turn(points[joined[nj - 1]], points[joined[0]], points[joined[1]]) < 0
					|| CornerCount(joined, points) > B2_MAX_POLYGON_VERTICES)
				{
					continue;
				}

				edges.erase(edgeKey(u, v));
				edges.erase(edgeKey(v, u));
				for (size_t i = 0; i < nj; i++)
					edges[edgeKey(joined[i], joined[(i + 1) % nj])] = p;
				a = std::move(joined);
				b.clear();
			}

			pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const std::vector<uint32_t>& piece)
				{
					return piece.empty();
				}), pieces.end());
			return pieces;
		}

		/// Polygon2D's convex pieces for an outline (simple polygon, either winding): one for a convex outline
		/// (a few over 8 corners), else its triangles merged into convex pieces. Slivers Box2D can't take are skipped.
		/// @return false if the outline has fewer than 3 corners.
		bool PolygonPieces(const std::vector<Vec2f>& points, std::vector<b2Hull>& pieces)
		{
			std::vector<Point> outline = ToPoints(points);
			CleanOutline(outline);
			if (outline.size() < 3)
				return false;

			if (IsConvexOutline(outline))
			{
				double area = 0;
				for (size_t i = 0; i < outline.size(); i++)
					area += Cross({ 0, 0 }, outline[i], outline[(i + 1) % outline.size()]);
				if (area < 0)
					std::reverse(outline.begin(), outline.end());
				AddConvexPieces(outline, pieces);
				return true;
			}

			std::vector<std::vector<Vec2f>> rings(1);
			for (auto& p : outline)
				rings[0].emplace_back((float)p.x, (float)p.y);
			std::vector<uint32_t> triangles = mapbox::earcut<uint32_t>(rings);
			for (auto& piece : MergeTriangles(triangles, outline))
			{
				//Box2D takes the corners only (straight ones would count against its 8)
				std::vector<Point> corners;
				for (size_t i = 0; i < piece.size(); i++)
				{
					const Point& prev = outline[piece[(i + piece.size() - 1) % piece.size()]];
					const Point& next = outline[piece[(i + 1) % piece.size()]];
					if (Turn(prev, outline[piece[i]], next) != 0)
						corners.push_back(outline[piece[i]]);
				}
				AddConvexPieces(corners, pieces);
			}
			return true;
		}
	}

	void Collider::SetBody(Body* body, const b2Filter& filter)
	{
		m_body = body;
		b2ShapeDef def = b2DefaultShapeDef();
		def.filter = filter;
		def.density = m_density;
		def.material.friction = m_friction;
		def.material.restitution = m_restitution;
		//One mass update for the whole collider, not one per shape
		def.updateBodyMass = false;
		CreateShapes(def);
		if (!m_shapes.empty())
		{
			b2Body_ApplyMassFromShapes(body->GetB2Body());
		}
	}

	void Collider::SetFilter(const b2Filter& filter)
	{
		for (auto& shape : m_shapes)
		{
			b2Shape_SetFilter(shape, filter);
		}
	}

	void Collider::DestroyShapes()
	{
		for (auto& shape : m_shapes)
		{
			if (b2Shape_IsValid(shape))
			{
				b2DestroyShape(shape, false);
			}
		}
		m_shapes.clear();
		m_body = nullptr;
	}

	///
	///
	///Box
	///
	///

	Box2D::Box2D()
	{
		m_polygon = b2MakeBox(0.5f, 0.5f);
	}

	Box2D::Box2D(Vec2f dimensions)
	{
		m_polygon = b2MakeBox(dimensions.x * 0.5f, dimensions.y * 0.5f);
	}

	Box2D::Box2D(float width, float height)
	{
		m_polygon = b2MakeBox(width * 0.5f, height * 0.5f);
	}

	Box2D::Box2D(Vec2f dimensions, Vec2f offset, float angleDegrees)
	{
		m_polygon = b2MakeOffsetBox(dimensions.x * 0.5f, dimensions.y * 0.5f, offset,
			b2MakeRot(Math::Radians(angleDegrees)));
	}

	void Box2D::CreateShapes(const b2ShapeDef& def)
	{
		m_shapes.emplace_back(b2CreatePolygonShape(m_body->GetB2Body(), &def, &m_polygon));
	}

	void Box2D::SetupRender(ColliderRender* render)
	{
		render->wire = makesptr<WireRender>(m_polygon.count + 2);
		for (int i = 0; i < m_polygon.count; i++)
		{
			render->wire->AddPoint(m_polygon.vertices[i]);
		}
		render->wire->AddPoint(m_polygon.vertices[0]);
		render->wire->SetColor(Vec4f(0, 1, 0, 1));
	}

	///
	///
	///Circle
	///
	///

	Circle2D::Circle2D()
	{
		m_circle = b2Circle{ { 0, 0 }, 1.f };
	}
	Circle2D::Circle2D(float radius)
	{
		m_circle = b2Circle{ { 0, 0 }, radius };
	}
	Circle2D::Circle2D(float radius, Vec2f offset)
	{
		m_circle = b2Circle{ offset, radius };
	}

	void Circle2D::CreateShapes(const b2ShapeDef& def)
	{
		m_shapes.emplace_back(b2CreateCircleShape(m_body->GetB2Body(), &def, &m_circle));
	}

	void Circle2D::SetupRender(ColliderRender* render)
	{
		render->wire = makesptr<WireRender>(21);
		for (int i = 0; i < 21; i++)
		{
			Vec2f dir = Math::AngleToVec((float)i / (float)20 * 360) * m_circle.radius;
			render->wire->AddPoint(Vec2f(m_circle.center) + dir);
		}
		render->wire->SetColor(Vec4f(0, 1, 0, 1));
	}

	///
	///
	///Hull
	///
	///

	Hull2D::Hull2D()
	{
	}

	Hull2D::Hull2D(std::vector<Vec2f> points, float radius) :
		m_radius(radius)
	{
		AddHull(points);
	}

	void Hull2D::AddHull(const std::vector<Vec2f>& points)
	{
		if (m_body)
		{
			LOG_WARN("Hull2D::AddHull called after the collider was added to a Body: ignored.");
			return;
		}
		std::vector<Point> hull = ConvexHull(ToPoints(points));
		if (hull.size() < 3 || AddConvexPieces(hull, m_pieces) > 0)
		{
			LOG_ERROR("Hull2D: a hull of {0} points is degenerate (fewer than 3 distinct points, all in a line, "
				"or too small): skipped.", points.size());
		}
	}

	void Hull2D::AddHull(const b2Hull& hull)
	{
		if (m_body)
		{
			LOG_WARN("Hull2D::AddHull called after the collider was added to a Body: ignored.");
			return;
		}
		if (hull.count < 3)
		{
			LOG_ERROR("Hull2D: empty b2Hull (b2ComputeHull failed): skipped.");
			return;
		}
		m_pieces.push_back(hull);
	}

	void Hull2D::SetRadius(float radius)
	{
		if (m_body)
		{
			LOG_WARN("Hull2D::SetRadius called after the collider was added to a Body: ignored.");
			return;
		}
		m_radius = radius;
	}

	size_t Hull2D::GetPieceCount() const
	{
		return m_pieces.size();
	}

	void Hull2D::CreateShapes(const b2ShapeDef& def)
	{
		if (m_pieces.empty())
		{
			LOG_ERROR("Hull2D collider has no hull. Cannot add collider to body.");
			return;
		}
		b2BodyId body = m_body->GetB2Body();
		for (auto& piece : m_pieces)
		{
			b2Polygon polygon = b2MakePolygon(&piece, m_radius);
			m_shapes.emplace_back(b2CreatePolygonShape(body, &def, &polygon));
		}
	}

	void Hull2D::SetupRender(ColliderRender* render)
	{
		//One line strip: each piece drawn closed, one after the other
		unsigned int count = 0;
		for (auto& piece : m_pieces)
		{
			count += piece.count + 1;
		}
		render->wire = makesptr<WireRender>(count + 2);
		for (auto& piece : m_pieces)
		{
			for (int i = 0; i < piece.count; i++)
			{
				render->wire->AddPoint(Vec2f(piece.points[i]));
			}
			render->wire->AddPoint(Vec2f(piece.points[0]));
		}
		render->wire->SetColor(Vec4f(0, 1, 0, 1));
	}

	///
	///
	///Polygon
	///
	///

	Polygon2D::Polygon2D()
	{
		m_points.emplace_back(std::vector<Vec2f>());
	}
	Polygon2D::Polygon2D(std::vector<Vec2f> points)
	{
		m_points.emplace_back(points);
	}

	void Polygon2D::CreateShapes(const b2ShapeDef& def)
	{
		std::vector<b2Hull> pieces;
		if (!PolygonPieces(m_points[0], pieces))
		{
			LOG_ERROR("Polygon2D collider have less than 3 vertices. Cannot add collider to body.");
			return;
		}

		b2BodyId body = m_body->GetB2Body();
		for (auto& piece : pieces)
		{
			b2Polygon polygon = b2MakePolygon(&piece, 0);
			m_shapes.emplace_back(b2CreatePolygonShape(body, &def, &polygon));
		}
		if (m_shapes.empty())
		{
			LOG_ERROR("Polygon2D collider is degenerate (too thin or too small): no shape made.");
		}
	}

	void Polygon2D::SetupRender(ColliderRender* render)
	{
		auto& points = m_points[0];
		render->wire = makesptr<WireRender>((unsigned int)points.size() + 2);
		for (auto& point : points)
		{
			render->wire->AddPoint(point);
		}
		if (!points.empty())
		{
			render->wire->AddPoint(points[0]);
		}
		render->wire->SetColor(Vec4f(0, 1, 0, 1));
	}

	void Polygon2D::AddPoint(Vec2f point)
	{
		m_points[0].emplace_back(point);
	}
	void Polygon2D::SetPoints(std::vector<Vec2f>& points)
	{
		m_points[0] = points;
	}
}
