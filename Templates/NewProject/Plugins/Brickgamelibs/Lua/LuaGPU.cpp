// =============================================================================
//  LuaGPU.cpp (Brickgamelibs for Lua) - the GPU table: which graphics API / card is in use.
//
//      UI.SetText("HUD/Info", GPU.Summary())      -- "OpenGL 4.6 on NVIDIA GeForce RTX 4050 Laptop GPU"
//      if GPU.IsVulkan() then ... end
//
//  Same names as the C++ helper (Brickgamelibs/GPU.h): API, Version, Name, Type, Driver,
//  IsVulkan, IsOpenGL, Summary.
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/GPU.h"

namespace BE {
namespace LuaLibs {

static int PushStr(lua_State* L, const std::string& s) { lua_pushstring(L, s.c_str()); return 1; }

static const luaL_Reg kGPU[] = {
    {"API",      [](lua_State* L) { return PushStr(L, GPU::API()); }},
    {"Version",  [](lua_State* L) { return PushStr(L, GPU::Version()); }},
    {"Name",     [](lua_State* L) { return PushStr(L, GPU::Name()); }},
    {"Type",     [](lua_State* L) { return PushStr(L, GPU::Type()); }},
    {"Driver",   [](lua_State* L) { return PushStr(L, GPU::Driver()); }},
    {"IsVulkan", [](lua_State* L) { lua_pushboolean(L, GPU::IsVulkan()); return 1; }},
    {"IsOpenGL", [](lua_State* L) { lua_pushboolean(L, GPU::IsOpenGL()); return 1; }},
    {"Summary",  [](lua_State* L) { return PushStr(L, GPU::Summary()); }},
    {nullptr, nullptr}
};

void OpenGPU(lua_State* L)
{
    AddFunctions(L, "GPU", kGPU);
}

} // namespace LuaLibs
} // namespace BE
