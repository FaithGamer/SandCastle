#pragma once

/// @file PhysicsEngine.h
/// @brief Aggregate include for the Physics module: a Box2D (v3) wrapper exposing
/// Body components (Static/Kinematic/Dynamic), Colliders (Box2D, Circle2D,
/// Hull2D, Polygon2D), raycast/overlap queries, the PhysicsSystem that steps the
/// world and syncs bodies with their entity's Transform, and the collider debug draw.

#include "SandCastle/Core/Bitmask.h"
#include "SandCastle/Physics/Body.h"
#include "SandCastle/Physics/Physics.h"
#include "SandCastle/Physics/PhysicsSystem.h"
#include "SandCastle/Physics/ColliderRenderDebugSystem.h"
