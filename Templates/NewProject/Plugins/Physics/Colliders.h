// =============================================================================
//  Colliders.h  (Plugin)  -  Shapes used for collisions.
//
//  BoxCollider, SphereCollider, MeshCollider.  A brick with a collider but no
//  DynamicBone is static (floors, walls).  Notes on this first version:
//    * Boxes are treated as axis-aligned in world space (rotation enlarges them).
//    * MeshCollider uses the mesh's bounding box.
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"

namespace BE {

struct WorldShape {
    enum Kind { Sphere, Box } kind = Box;
    vec3  center { 0.0f };      // sphere center
    float radius = 0.5f;
    vec3  min { 0.0f }, max { 0.0f };   // box (world-space AABB)
};

class Collider : public Component, public IGizmoSource {
public:
    vec3  center { 0.0f };       // offset from the brick, local space
    bool  isTrigger = false;     // no pushing; fires OnTriggerEnter instead
    float bounciness = 0.0f;     // 0 = no bounce, 1 = perfect bounce
    float friction = 0.4f;

    virtual WorldShape GetWorldShape() const = 0;
    virtual void DrawGizmo(const vec4& color) const;   // editor outline
    void DrawGizmos(bool selected) override {           // green, like Unity
        DrawGizmo(selected ? vec4(0.4f, 1.0f, 0.4f, 1.0f) : vec4(0.4f, 1.0f, 0.4f, 0.45f));
    }

protected:
    void ReflectCommon(Reflector& r) {
        r.Field("Is Trigger", isTrigger);
        r.Field("Center", center);
        r.Field("Bounciness", bounciness, Range(0.0f, 1.0f));
        r.Field("Friction", friction, Range(0.0f, 1.0f));
    }
};

class BoxCollider : public Collider {
    BRICK_COMPONENT(BoxCollider)
public:
    vec3 size { 1.0f };
    WorldShape GetWorldShape() const override;
    void Reflect(Reflector& r) override { ReflectCommon(r); r.Field("Size", size); }
};

class SphereCollider : public Collider {
    BRICK_COMPONENT(SphereCollider)
public:
    float radius = 0.5f;
    WorldShape GetWorldShape() const override;
    void DrawGizmo(const vec4& color) const override;
    void Reflect(Reflector& r) override { ReflectCommon(r); r.Field("Radius", radius); }
};

class MeshCollider : public Collider {
    BRICK_COMPONENT(MeshCollider)
public:
    WorldShape GetWorldShape() const override;
    void Reflect(Reflector& r) override {
        ReflectCommon(r);
        r.Info("Uses the bounding box of this brick's Mesh Renderer.");
    }
};

} // namespace BE
