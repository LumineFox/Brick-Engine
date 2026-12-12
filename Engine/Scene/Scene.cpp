#include "Scene/Scene.h"
#include "Scene/UILayer.h"
#include "Core/Log.h"
#include <algorithm>
#include <random>

namespace BE {

// ---- Systems registry -------------------------------------------------------
static std::vector<SceneSystem*>& SystemList() { static std::vector<SceneSystem*> s; return s; }
void SceneSystem::Register(SceneSystem* system) { SystemList().push_back(system); }
void SceneSystem::Unregister(SceneSystem* system)
{
    auto& l = SystemList();
    l.erase(std::remove(l.begin(), l.end(), system), l.end());
}

bool SafeCall(Component* c, const char* callbackName, const std::function<void()>& fn)
{
    try { fn(); return true; }
    catch (const std::exception& e) {
        Log::Error("Exception in %s.%s() on brick '%s': %s  -> component disabled",
                   c->TypeName(), callbackName, c->GetBrick() ? c->GetBrick()->name.c_str() : "?", e.what());
    }
    catch (...) {
        Log::Error("Unknown exception in %s.%s() on brick '%s'  -> component disabled",
                   c->TypeName(), callbackName, c->GetBrick() ? c->GetBrick()->name.c_str() : "?");
    }
    c->enabled = false;
    return false;
}
const std::vector<SceneSystem*>& SceneSystem::All() { return SystemList(); }

// ---- Scene --------------------------------------------------------------------
static Scene* g_activeScene = nullptr;
static std::vector<Scene*> g_playingScenes;
Scene* Scene::Active() { return g_activeScene; }
Scene* Scene::SetActive(Scene* s) { Scene* before = g_activeScene; g_activeScene = s; return before; }
const std::vector<Scene*>& Scene::PlayingScenes() { return g_playingScenes; }
static void ForgetPlaying(Scene* s)
{
    g_playingScenes.erase(std::remove(g_playingScenes.begin(), g_playingScenes.end(), s), g_playingScenes.end());
    if (g_activeScene == s) g_activeScene = g_playingScenes.empty() ? nullptr : g_playingScenes.front();
}

Scene::Scene() : m_ui(std::make_unique<UIDocument>()) {}

UIDocument&       Scene::UI()       { return *m_ui; }
const UIDocument& Scene::UI() const { return *m_ui; }
Scene::~Scene() { m_playing = false; ForgetPlaying(this); Clear(); }

uint64_t Scene::NewId()
{
    static std::mt19937_64 rng{ std::random_device{}() };
    uint64_t id = 0;
    while (id == 0) id = rng() >> 11;   // 53 bits: stays exact if a JSON tool reads it as a double
    return id;
}

Brick* Scene::CreateBrick(const std::string& brickName, Brick* parent, uint64_t id)
{
    if (id == 0 || m_bricks.count(id)) id = NewId();
    auto brick = std::make_unique<Brick>();
    Brick* b = brick.get();
    b->id = id;
    b->name = brickName;
    b->m_scene = this;
    b->m_parent = parent;
    m_bricks[id] = std::move(brick);
    if (parent) parent->m_children.push_back(b);
    else        m_roots.push_back(b);
    return b;
}

Brick* Scene::Find(uint64_t id) const
{
    auto it = m_bricks.find(id);
    return it == m_bricks.end() ? nullptr : it->second.get();
}

Brick* Scene::FindByName(const std::string& brickName) const
{
    for (Brick* b : AllBricks()) if (b->name == brickName) return b;
    return nullptr;
}

void Scene::CollectAll(Brick* b, std::vector<Brick*>& out) const
{
    out.push_back(b);
    for (Brick* c : b->m_children) CollectAll(c, out);
}

std::vector<Brick*> Scene::AllBricks() const
{
    std::vector<Brick*> out;
    out.reserve(m_bricks.size());
    for (Brick* r : m_roots) CollectAll(r, out);
    return out;
}

void Scene::ForEach(const std::function<void(Brick*)>& fn) const
{
    for (Brick* b : AllBricks()) fn(b);
}

void Scene::SetRootIndex(Brick* root, int index)
{
    if (root->m_parent) return;
    root->SetSiblingIndex(index);
}

void Scene::RemoveFromParentList(Brick* b)
{
    auto& list = b->m_parent ? b->m_parent->m_children : m_roots;
    list.erase(std::remove(list.begin(), list.end(), b), list.end());
}

// ---- Destroying -------------------------------------------------------------
void Scene::DestroyBrick(Brick* brick)
{
    if (!brick || brick->m_pendingDestroy) return;
    if (destroyMode == DestroyMode::Immediate || !m_playing) { DestroyImmediate(brick); return; }
    brick->m_pendingDestroy = true;              // hidden + skipped from now on
    m_pendingDestroy.push_back(brick->id);
}

void Scene::DestroyImmediate(Brick* brick)
{
    if (brick) DestroyRecursive(brick);
}

void Scene::DestroyRecursive(Brick* b)
{
    std::vector<Brick*> children = b->m_children;   // copy: the list shrinks as we go
    for (Brick* c : children) DestroyRecursive(c);

    if (m_playing) {
        for (auto& c : b->m_components) {
            Component* comp = c.get();
            if (comp->m_awoken) SafeCall(comp, "OnDestroy", [comp] { comp->OnDestroy(); });
        }
        for (SceneSystem* s : SceneSystem::All()) s->OnBrickDestroyed(*this, b);
    }
    RemoveFromParentList(b);
    m_bricks.erase(b->id);   // unique_ptr frees the Brick and its components
}

static size_t SubtreeSize(const Brick* b)
{
    size_t n = 1;
    for (const Brick* c : b->GetChildren()) n += SubtreeSize(c);
    return n;
}

void Scene::CollectGarbage(bool everything)
{
    if (m_pendingDestroy.empty()) return;
    size_t budget = (destroyMode == DestroyMode::Incremental && !everything)
                  ? (size_t)std::max(1, incrementalBudget) : (size_t)-1;
    size_t freed = 0, i = 0;
    for (; i < m_pendingDestroy.size() && freed < budget; ++i) {
        Brick* b = Find(m_pendingDestroy[i]);
        if (!b) continue;                  // already freed together with its parent
        freed += SubtreeSize(b);
        DestroyRecursive(b);
    }
    m_pendingDestroy.erase(m_pendingDestroy.begin(), m_pendingDestroy.begin() + (long)i);
}

void Scene::Clear()
{
    m_pendingDestroy.clear();
    std::vector<Brick*> roots = m_roots;
    for (Brick* r : roots) DestroyRecursive(r);
    m_bricks.clear();
    m_roots.clear();
    if (m_ui) m_ui->Clear();
}

// ---- Play mode ----------------------------------------------------------------
void Scene::OnComponentAdded(Component* c)
{
    if (!m_playing || !c->m_brick->IsActiveInHierarchy()) return;
    c->m_awoken = true;
    SafeCall(c, "Awake", [c] { c->Awake(); });   // Start() runs before the next Update
}

void Scene::BeginPlay()
{
    m_playing = true;
    m_paused = false;
    m_time = 0.0f;
    g_activeScene = this;
    if (std::find(g_playingScenes.begin(), g_playingScenes.end(), this) == g_playingScenes.end()) g_playingScenes.push_back(this);
    m_fixedAccumulator = 0.0f;
    for (SceneSystem* s : SceneSystem::All()) s->OnBeginPlay(*this);
    for (Brick* b : AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        for (size_t i = 0; i < b->m_components.size(); ++i) {
            Component* c = b->m_components[i].get();
            if (!c->m_awoken) { c->m_awoken = true; SafeCall(c, "Awake", [c] { c->Awake(); }); }
        }
    }
}

void Scene::EndPlay()
{
    if (!m_playing) return;
    for (SceneSystem* s : SceneSystem::All()) s->OnEndPlay(*this);
    CollectGarbage(true);
    m_playing = false;
    m_paused = false;
    if (m_ui) m_ui->ReleasePointer();
    ForgetPlaying(this);
}

void Scene::RunStartIfNeeded()
{
    for (Brick* b : AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        uint64_t id = b->id;
        for (size_t i = 0; i < b->m_components.size(); ++i) {
            Component* c = b->m_components[i].get();
            if (!c->m_awoken) { c->m_awoken = true; SafeCall(c, "Awake", [c] { c->Awake(); }); }
            if (!Find(id)) break;
            if (c->enabled && !c->m_started) { c->m_started = true; SafeCall(c, "Start", [c] { c->Start(); }); }
            if (!Find(id)) break;
        }
    }
}

// Calls fn on every enabled, started component of every active brick.
// Safe even if a component destroys bricks (Immediate mode) while we iterate.
template<class Fn>
static void ForEachLiveComponent(Scene& scene, Fn fn)
{
    std::vector<uint64_t> ids;
    for (Brick* b : scene.AllBricks()) ids.push_back(b->id);
    for (uint64_t id : ids) {
        Brick* b = scene.Find(id);
        if (!b || !b->IsActiveInHierarchy()) continue;
        for (size_t i = 0; i < b->GetComponents().size(); ++i) {
            Component* c = b->GetComponents()[i].get();
            fn(c);
            if (!scene.Find(id)) break;
        }
    }
}

void Scene::Step() { if (m_playing && m_paused) m_stepOnce = true; }

void Scene::Tick(float dt)
{
    if (!m_playing) return;
    if (m_paused && !m_stepOnce) return;
    if (m_stepOnce) { dt = fixedTimestep; m_stepOnce = false; }
    dt = std::min(dt, 0.25f);   // after a breakpoint/hitch, don't simulate a huge jump
    m_time += dt;

    RunStartIfNeeded();

    // Fixed steps (physics rate, Project Settings > Physics > Fixed Timestep)
    m_fixedAccumulator += dt;
    int steps = 0;
    while (m_fixedAccumulator >= fixedTimestep && steps < maxFixedStepsPerFrame) {
        float fdt = fixedTimestep;
        ForEachLiveComponent(*this, [&](Component* c) {
            if (c->enabled && c->m_started) SafeCall(c, "FixedUpdate", [c, fdt] { c->FixedUpdate(fdt); });
        });
        for (SceneSystem* s : SceneSystem::All()) {
            try { s->FixedUpdate(*this, fixedTimestep); }
            catch (const std::exception& e) { Log::Error("Exception in system %s: %s", s->Name(), e.what()); }
        }
        m_fixedAccumulator -= fixedTimestep;
        ++steps;
    }
    if (steps == maxFixedStepsPerFrame) m_fixedAccumulator = 0.0f;

    ForEachLiveComponent(*this, [&](Component* c) {
        if (c->enabled && c->m_started) SafeCall(c, "Update", [c, dt] { c->Update(dt); });
    });
    for (SceneSystem* s : SceneSystem::All()) {
        try { s->Update(*this, dt); }
        catch (const std::exception& e) { Log::Error("Exception in system %s: %s", s->Name(), e.what()); }
    }
    ForEachLiveComponent(*this, [&](Component* c) {
        if (c->enabled && c->m_started) SafeCall(c, "LateUpdate", [c, dt] { c->LateUpdate(dt); });
    });

    CollectGarbage();
}

} // namespace BE
