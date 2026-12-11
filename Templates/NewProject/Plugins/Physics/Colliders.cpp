#include "Physics/Colliders.h"
#include "Rendering/MeshRenderer.h"
#include "Graphics/Mesh.h"
#include "Graphics/DebugDraw.h"
#include "Scene/Brick.h"
#include <algorithm>
#include <cmath>

namespace BE {

// World-space AABB of a local box (min..max) transformed by m
static WorldShape BoxFromLocal(const mat4& m, const vec3& mn, const vec3& mx)
{
    WorldShape s;
    s.kind = WorldShape::Box;
    s.min = vec3(1e30f); s.max = vec3(-1e30f);
    for (int i = 0; i < 8; ++i) {
        vec3 local((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
        vec3 w = vec3(m * vec4(local, 1.0f));
        s.min = glm::min(s.min, w);
        s.max = glm::max(s.max, w);
    }
    return s;
}

void Collider::DrawGizmo(const vec4& color) const
{
    WorldShape s = GetWorldShape();
    DebugDraw::Box(mat4(1.0f), s.min, s.max, color);
}

WorldShape BoxCollider::GetWorldShape() const
{
    vec3 half = size * 0.5f;
    return BoxFromLocal(GetBrick()->WorldMatrix(), center - half, center + half);
}

WorldShape SphereCollider::GetWorldShape() const
{
    mat4 m = GetBrick()->WorldMatrix();
    WorldShape s;
    s.kind = WorldShape::Sphere;
    s.center = vec3(m * vec4(center, 1.0f));
    float sx = glm::length(vec3(m[0])), sy = glm::length(vec3(m[1])), sz = glm::length(vec3(m[2]));
    s.radius = radius * std::max(sx, std::max(sy, sz));
    s.min = s.center - vec3(s.radius);
    s.max = s.center + vec3(s.radius);
    return s;
}

void SphereCollider::DrawGizmo(const vec4& color) const
{
    WorldShape s = GetWorldShape();
    DebugDraw::Sphere(s.center, s.radius, color);
}

WorldShape MeshCollider::GetWorldShape() const
{
    vec3 mn(-0.5f), mx(0.5f);
    if (MeshRenderer* mr = GetComponent<MeshRenderer>())
        if (Mesh* mesh = mr->GetMesh()) { mn = mesh->boundsMin; mx = mesh->boundsMax; }
    // Give flat meshes (planes) a little thickness so things don't fall through
    for (int i = 0; i < 3; ++i) if (mx[i] - mn[i] < 0.02f) { mn[i] -= 0.01f; mx[i] += 0.01f; }
    return BoxFromLocal(GetBrick()->WorldMatrix(), mn + center, mx + center);
}

REGISTER_COMPONENT(BoxCollider,    "Physics/Box Collider")
REGISTER_COMPONENT(SphereCollider, "Physics/Sphere Collider")
REGISTER_COMPONENT(MeshCollider,   "Physics/Mesh Collider")

} // namespace BE
