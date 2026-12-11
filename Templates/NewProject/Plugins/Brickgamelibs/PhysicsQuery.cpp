#include "Brickgamelibs/PhysicsQuery.h"
#include "Physics/Colliders.h"
#include "Scene/Scene.h"
#include <cmath>
#include <limits>
#include <algorithm>

namespace BE {

static bool RaySphere(const vec3& o, const vec3& d, const vec3& c, float r, float& t)
{
    vec3 oc = o - c;
    float b = glm::dot(oc, d), cc = glm::dot(oc, oc) - r * r;
    float disc = b * b - cc;
    if (disc < 0.0f) return false;
    float s = std::sqrt(disc);
    t = -b - s;
    if (t < 0.0f) t = -b + s;   // ray starts inside the sphere
    return t >= 0.0f;
}

static bool RayBox(const vec3& o, const vec3& d, const vec3& mn, const vec3& mx, float& t)
{
    float tmin = 0.0f, tmax = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-8f) { if (o[i] < mn[i] || o[i] > mx[i]) return false; continue; }
        float inv = 1.0f / d[i];
        float t1 = (mn[i] - o[i]) * inv, t2 = (mx[i] - o[i]) * inv;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    t = tmin;
    return true;
}

bool Physics::Raycast(const vec3& origin, const vec3& direction, float maxDistance, RaycastHit& hit, bool hitTriggers)
{
    Scene* scene = Scene::Active();
    if (!scene || glm::length(direction) < 1e-8f) return false;
    vec3 d = glm::normalize(direction);
    bool found = false;
    float best = maxDistance;
    for (Brick* b : scene->AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        for (Collider* c : b->GetComponents<Collider>()) {
            if (!c->enabled || (c->isTrigger && !hitTriggers)) continue;
            WorldShape s = c->GetWorldShape();
            float t;
            bool ok = s.kind == WorldShape::Sphere ? RaySphere(origin, d, s.center, s.radius, t)
                                                   : RayBox(origin, d, s.min, s.max, t);
            if (ok && t <= best) {
                best = t;
                hit.brick = b; hit.collider = c; hit.distance = t; hit.point = origin + d * t;
                found = true;
            }
        }
    }
    return found;
}

std::vector<Brick*> Physics::OverlapSphere(const vec3& center, float radius, bool includeTriggers)
{
    std::vector<Brick*> out;
    Scene* scene = Scene::Active();
    if (!scene) return out;
    for (Brick* b : scene->AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        for (Collider* c : b->GetComponents<Collider>()) {
            if (!c->enabled || (c->isTrigger && !includeTriggers)) continue;
            WorldShape s = c->GetWorldShape();
            bool touch = s.kind == WorldShape::Sphere
                       ? glm::length(s.center - center) <= s.radius + radius
                       : glm::length(glm::clamp(center, s.min, s.max) - center) <= radius;
            if (touch) { out.push_back(b); break; }
        }
    }
    return out;
}

} // namespace BE
