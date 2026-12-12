// =============================================================================
//  PhysicsSystem.cpp  (Plugin)  -  Moves DynamicBones and resolves collisions.
//  Runs every fixed step (Project Settings > Physics > Fixed Timestep).
//
//  This is a small, readable physics step - good for learning and simple
//  games.  Swap it for Jolt / Bullet / PhysX later by replacing this file.
// =============================================================================
#include "Physics/DynamicBone.h"
#include "Physics/Colliders.h"
#include "Scene/Scene.h"
#include <set>
#include <map>
#include <cmath>
#include <algorithm>

namespace BE {

namespace {

struct Body {
    Collider*    collider;
    DynamicBone* bone;     // null = static
    WorldShape   shape;
};

struct Contact { vec3 normal; float depth; };   // normal points from A to B

bool SphereSphere(const WorldShape& a, const WorldShape& b, Contact& c)
{
    vec3 d = b.center - a.center;
    float dist = glm::length(d), r = a.radius + b.radius;
    if (dist >= r) return false;
    c.normal = dist > 1e-6f ? d / dist : vec3(0, 1, 0);
    c.depth = r - dist;
    return true;
}

bool SphereBox(const WorldShape& s, const WorldShape& b, Contact& c)   // A = sphere, B = box
{
    vec3 q = glm::clamp(s.center, b.min, b.max);
    vec3 diff = s.center - q;
    float dist = glm::length(diff);
    if (dist > 1e-6f) {
        if (dist >= s.radius) return false;
        c.normal = -diff / dist;
        c.depth = s.radius - dist;
        return true;
    }
    // Sphere center is inside the box: push out through the nearest face
    float best = 1e30f; vec3 outward(0, 1, 0);
    for (int i = 0; i < 3; ++i) {
        float toMin = s.center[i] - b.min[i], toMax = b.max[i] - s.center[i];
        if (toMin < best) { best = toMin; outward = vec3(0); outward[i] = -1.0f; }
        if (toMax < best) { best = toMax; outward = vec3(0); outward[i] = 1.0f; }
    }
    c.normal = -outward;
    c.depth = s.radius + best;
    return true;
}

bool BoxBox(const WorldShape& a, const WorldShape& b, Contact& c)
{
    vec3 overlap = glm::min(a.max, b.max) - glm::max(a.min, b.min);
    if (overlap.x <= 0 || overlap.y <= 0 || overlap.z <= 0) return false;
    int axis = 0;
    if (overlap.y < overlap[axis]) axis = 1;
    if (overlap.z < overlap[axis]) axis = 2;
    float dir = ((b.min[axis] + b.max[axis]) - (a.min[axis] + a.max[axis])) >= 0 ? 1.0f : -1.0f;
    c.normal = vec3(0); c.normal[axis] = dir;
    c.depth = overlap[axis];
    return true;
}

bool Collide(const WorldShape& a, const WorldShape& b, Contact& c)
{
    if (a.kind == WorldShape::Sphere && b.kind == WorldShape::Sphere) return SphereSphere(a, b, c);
    if (a.kind == WorldShape::Sphere && b.kind == WorldShape::Box)    return SphereBox(a, b, c);
    if (a.kind == WorldShape::Box    && b.kind == WorldShape::Sphere) {
        if (!SphereBox(b, a, c)) return false;
        c.normal = -c.normal;
        return true;
    }
    return BoxBox(a, b, c);
}

void Notify(Brick* self, Brick* other, bool trigger, bool enter)
{
    std::vector<Component*> comps;
    for (auto& c : self->GetComponents()) comps.push_back(c.get());
    for (Component* c : comps) {
        if (!c->enabled) continue;
        if (trigger) enter ? c->OnTriggerEnter(other) : c->OnTriggerExit(other);
        else         enter ? c->OnCollisionEnter(other) : c->OnCollisionExit(other);
    }
}

} // namespace

class PhysicsSystem : public SceneSystem {
public:
    const char* Name() const override { return "Physics"; }

    // contacts are kept per scene (a Window Popup's scene has its own physics)
    void OnBeginPlay(Scene& scene) override { m_contacts.erase(&scene); }
    void OnEndPlay(Scene& scene) override   { m_contacts.erase(&scene); }

    void FixedUpdate(Scene& scene, float dt) override
    {
        // 1) Integrate: gravity + forces -> velocity -> position
        for (Brick* b : scene.AllBricks()) {
            if (!b->IsActiveInHierarchy()) continue;
            DynamicBone* bone = b->GetComponent<DynamicBone>();
            if (!bone || !bone->enabled || bone->isKinematic) continue;
            vec3 accel = bone->ConsumeForce() * bone->InverseMass();
            if (bone->useGravity) accel += scene.gravity;
            bone->velocity += accel * dt;
            bone->velocity *= 1.0f / (1.0f + bone->drag * dt);
            b->SetWorldPosition(b->WorldPosition() + bone->velocity * dt);
        }

        // 2) Gather colliders
        std::vector<Body> bodies;
        for (Brick* b : scene.AllBricks()) {
            if (!b->IsActiveInHierarchy()) continue;
            DynamicBone* bone = b->GetComponent<DynamicBone>();
            if (bone && !bone->enabled) bone = nullptr;
            for (Collider* c : b->GetComponents<Collider>())
                if (c->enabled) bodies.push_back({ c, bone, c->GetWorldShape() });
        }

        // 3) Detect + resolve (simple O(n^2): fine for hundreds of colliders)
        std::set<Pair> now;
        for (size_t i = 0; i < bodies.size(); ++i)
            for (size_t j = i + 1; j < bodies.size(); ++j) {
                Body& A = bodies[i]; Body& B = bodies[j];
                Brick* ba = A.collider->GetBrick(); Brick* bb = B.collider->GetBrick();
                if (ba == bb) continue;
                bool trigger = A.collider->isTrigger || B.collider->isTrigger;
                float invA = A.bone ? A.bone->InverseMass() : 0.0f;
                float invB = B.bone ? B.bone->InverseMass() : 0.0f;
                if (!trigger && invA + invB == 0.0f) continue;   // two static things
                Contact c;
                if (!Collide(A.shape, B.shape, c)) continue;
                now.insert(MakePair(ba->id, bb->id, trigger));
                if (trigger) continue;

                // push apart (by inverse mass)
                float total = invA + invB;
                if (invA > 0) ba->SetWorldPosition(ba->WorldPosition() - c.normal * (c.depth * invA / total));
                if (invB > 0) bb->SetWorldPosition(bb->WorldPosition() + c.normal * (c.depth * invB / total));

                // bounce + friction
                vec3 va = A.bone ? A.bone->velocity : vec3(0.0f);
                vec3 vb = B.bone ? B.bone->velocity : vec3(0.0f);
                vec3 rel = vb - va;
                float vn = glm::dot(rel, c.normal);
                if (vn < 0.0f) {
                    float e = std::max(A.collider->bounciness, B.collider->bounciness);
                    float jn = -(1.0f + e) * vn / total;
                    vec3 tangent = rel - vn * c.normal;
                    float mu = 0.5f * (A.collider->friction + B.collider->friction);
                    if (invA > 0) A.bone->velocity -= c.normal * (jn * invA) - tangent * (mu * invA / total);
                    if (invB > 0) B.bone->velocity += c.normal * (jn * invB) - tangent * (mu * invB / total);
                }
            }

        // 4) Enter / Exit events
        std::set<Pair>& before = m_contacts[&scene];
        std::set<Pair> old = before;
        before = now;
        for (const Pair& p : now)
            if (!old.count(p)) Fire(scene, p, true);
        for (const Pair& p : old)
            if (!now.count(p)) Fire(scene, p, false);
    }

    void OnBrickDestroyed(Scene& scene, Brick* b) override
    {
        auto found = m_contacts.find(&scene);
        if (found == m_contacts.end()) return;
        auto& contacts = found->second;
        for (auto it = contacts.begin(); it != contacts.end();)
            if (it->a == b->id || it->b == b->id) it = contacts.erase(it); else ++it;
    }

private:
    struct Pair {
        uint64_t a, b; bool trigger;
        bool operator<(const Pair& o) const { return a != o.a ? a < o.a : b != o.b ? b < o.b : trigger < o.trigger; }
    };
    static Pair MakePair(uint64_t x, uint64_t y, bool t) { return x < y ? Pair{ x, y, t } : Pair{ y, x, t }; }

    void Fire(Scene& scene, const Pair& p, bool enter)
    {
        Brick* a = scene.Find(p.a);
        Brick* b = scene.Find(p.b);
        if (!a || !b) return;
        Notify(a, b, p.trigger, enter);
        if ((a = scene.Find(p.a)) && (b = scene.Find(p.b))) Notify(b, a, p.trigger, enter);
    }

    std::map<const Scene*, std::set<Pair>> m_contacts;
};

REGISTER_SYSTEM(PhysicsSystem)
REGISTER_COMPONENT(DynamicBone, "Physics/Dynamic Bone (Rigidbody)")

} // namespace BE
