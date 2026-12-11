// =============================================================================
//  LuaBricks.cpp (Brickgamelibs for Lua) - Bricks, Timers and Physics.
//
//      local player = Bricks.Find("Player")
//      local ball = Bricks.SpawnShape(Bricks.Sphere, vec3(0, 5, 0), Random.Color())
//      Bricks.Destroy(ball, 3)                           -- gone after 3 seconds
//      for _, b in ipairs(Bricks.FindAll("Light")) do ... end
//
//      Timers.After(2, function() print("2 seconds later") end)
//      local id = Timers.Every(0.5, function() Shoot() end)
//      Timers.Cancel(id)
//      (a timer belongs to the script's brick: destroy the brick and its timers stop)
//
//      local hit = Physics.Raycast(origin, direction, 50)
//      if hit then print(hit.brick.name, hit.distance, hit.point) end
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/Bricks.h"
#include "Brickgamelibs/Timers.h"
#include "Brickgamelibs/PhysicsQuery.h"
#include "Brickgamelibs/Components.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include <memory>

namespace BE {
namespace LuaLibs {

static void PushBricks(lua_State* L, const std::vector<Brick*>& list)
{
    lua_createtable(L, (int)list.size(), 0);
    for (size_t i = 0; i < list.size(); ++i) { PushBrick(L, list[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); }
}

// Every brick (active) that has a component with this type name
static std::vector<Brick*> WithComponent(const std::string& type, bool firstOnly)
{
    std::vector<Brick*> out;
    if (Scene* s = Scene::Active())
        for (Brick* b : s->AllBricks())
            if (b->IsActiveInHierarchy() && Comps::Get(b, type)) { out.push_back(b); if (firstOnly) break; }
    return out;
}

static const luaL_Reg kBricks[] = {
    {"Find",         [](lua_State* L) { PushBrick(L, Bricks::Find(CheckString(L, 1))); return 1; }},
    {"FindAllNamed", [](lua_State* L) { PushBricks(L, Bricks::FindAllNamed(CheckString(L, 1))); return 1; }},
    {"FindFirst",    [](lua_State* L) { auto v = WithComponent(CheckString(L, 1), true); PushBrick(L, v.empty() ? nullptr : v[0]); return 1; }},  // by component type
    {"FindAll",      [](lua_State* L) { PushBricks(L, WithComponent(CheckString(L, 1), false)); return 1; }},
    {"Spawn",        [](lua_State* L) { PushBrick(L, Bricks::Spawn(OptString(L, 1, "Brick"), OptVec3(L, 2, vec3(0.0f)), OptBrick(L, 3))); return 1; }},
    {"SpawnShape",   [](lua_State* L) {
        PushBrick(L, Bricks::SpawnShape((Bricks::Shape)luaL_checkinteger(L, 1), OptVec3(L, 2, vec3(0.0f)), OptVec4(L, 3, vec4(1.0f)), OptBool(L, 4, true)));
        return 1; }},
    {"Clone",        [](lua_State* L) {
        Brick* original = CheckBrick(L, 1);
        PushBrick(L, lua_isnoneornil(L, 2) ? Bricks::Clone(original) : Bricks::Clone(original, CheckVec3(L, 2)));
        return 1; }},
    {"Destroy",      [](lua_State* L) { Bricks::Destroy(CheckBrick(L, 1), OptFloat(L, 2, 0.0f)); return 0; }},
    {"Translate",    [](lua_State* L) { Bricks::Translate(CheckBrick(L, 1), CheckVec3(L, 2), OptBool(L, 3, true)); return 0; }},
    {"LookAt",       [](lua_State* L) { Bricks::LookAt(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"Distance",     [](lua_State* L) { lua_pushnumber(L, Bricks::Distance(CheckBrick(L, 1), CheckBrick(L, 2))); return 1; }},
    {"DirectionTo",  [](lua_State* L) { PushVec3(L, Bricks::DirectionTo(CheckBrick(L, 1), CheckBrick(L, 2))); return 1; }},
    {nullptr, nullptr}
};

// ---- Timers: keeps the Lua function alive until the timer is gone ----
struct LuaFunctionRef {
    lua_State* L = nullptr; uint32_t serial = 0; int ref = LUA_NOREF;
    ~LuaFunctionRef() { if (IsStateOpen(L, serial)) luaL_unref(L, LUA_REGISTRYINDEX, ref); }
};

static std::function<void()> MakeCallback(lua_State* L, int fnIdx, Brick* owner)
{
    luaL_checktype(L, fnIdx, LUA_TFUNCTION);
    lua_pushvalue(L, fnIdx);
    auto fn = std::make_shared<LuaFunctionRef>();      // built in place: a copy would unref it early
    fn->L = L;
    fn->serial = StateSerial(L);
    fn->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    uint64_t ownerId = owner ? owner->id : 0;
    return [fn, ownerId]() {
        if (!IsStateOpen(fn->L, fn->serial)) return;      // the scripts were stopped/reloaded
        lua_State* L = fn->L;
        Scene* s = Scene::Active();
        SetCurrentBrick(L, s ? s->Find(ownerId) : nullptr);
        lua_rawgeti(L, LUA_REGISTRYINDEX, fn->ref);
        SafeCall(L, 0, 0, "Lua timer");
    };
}

static const luaL_Reg kTimers[] = {
    // Timers.After(seconds, function [, ownerBrick])  - owner defaults to the script's brick
    {"After", [](lua_State* L) {
        Brick* owner = lua_isnoneornil(L, 3) ? CurrentBrick(L) : CheckBrick(L, 3);
        lua_pushinteger(L, Timers::After(CheckFloat(L, 1), MakeCallback(L, 2, owner), owner)); return 1; }},
    {"Every", [](lua_State* L) {
        Brick* owner = lua_isnoneornil(L, 3) ? CurrentBrick(L) : CheckBrick(L, 3);
        lua_pushinteger(L, Timers::Every(CheckFloat(L, 1), MakeCallback(L, 2, owner), owner)); return 1; }},
    {"Cancel",    [](lua_State* L) { Timers::Cancel((int)luaL_checkinteger(L, 1)); return 0; }},
    {"CancelAll", [](lua_State* L) { Timers::CancelAll(lua_isnoneornil(L, 1) ? CurrentBrick(L) : CheckBrick(L, 1)); return 0; }},
    {"Count",     [](lua_State* L) { lua_pushinteger(L, Timers::Count()); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kPhysics[] = {
    // Physics.Raycast(origin, direction [, maxDistance = 1000, hitTriggers = false])
    //   -> nil, or a table { brick = ..., point = vec3, distance = number }
    {"Raycast", [](lua_State* L) {
        RaycastHit hit;
        if (!Physics::Raycast(CheckVec3(L, 1), CheckVec3(L, 2), OptFloat(L, 3, 1000.0f), hit, OptBool(L, 4, false))) { lua_pushnil(L); return 1; }
        lua_createtable(L, 0, 3);
        PushBrick(L, hit.brick);              lua_setfield(L, -2, "brick");
        PushVec3(L, hit.point);               lua_setfield(L, -2, "point");
        lua_pushnumber(L, hit.distance);      lua_setfield(L, -2, "distance");
        return 1; }},
    {"OverlapSphere", [](lua_State* L) { PushBricks(L, Physics::OverlapSphere(CheckVec3(L, 1), CheckFloat(L, 2), OptBool(L, 3, true))); return 1; }},
    {nullptr, nullptr}
};

void OpenBricks(lua_State* L)
{
    AddFunctions(L, "Bricks", kBricks);
    SetNumber(L, "Bricks", "Cube", Bricks::Cube);
    SetNumber(L, "Bricks", "Sphere", Bricks::Sphere);
    SetNumber(L, "Bricks", "Plane", Bricks::Plane);
    SetNumber(L, "Bricks", "Cylinder", Bricks::Cylinder);
    AddFunctions(L, "Timers", kTimers);
    AddFunctions(L, "Physics", kPhysics);
}

} // namespace LuaLibs
} // namespace BE
