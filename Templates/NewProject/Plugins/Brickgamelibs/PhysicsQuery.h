// =============================================================================
//  PhysicsQuery.h (Brickgamelibs) - ask the physics world questions.
//
//      RaycastHit hit;
//      if (Physics::Raycast(eye, forward, 50.0f, hit))
//          Log::Info("Looking at %s, %.1f m away", hit.brick->name.c_str(), hit.distance);
//
//      for (Brick* b : Physics::OverlapSphere(explosionPos, 4.0f)) ...
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <vector>

namespace BE {

class Brick;
class Collider;

struct RaycastHit {
    Brick*    brick = nullptr;
    Collider* collider = nullptr;
    vec3      point { 0.0f };
    float     distance = 0.0f;
};

struct Physics {
    // Closest collider hit by the ray (triggers are ignored unless hitTriggers)
    static bool Raycast(const vec3& origin, const vec3& direction, float maxDistance, RaycastHit& hit,
                        bool hitTriggers = false);
    // Every brick whose collider touches the sphere
    static std::vector<Brick*> OverlapSphere(const vec3& center, float radius, bool includeTriggers = true);
};

} // namespace BE
