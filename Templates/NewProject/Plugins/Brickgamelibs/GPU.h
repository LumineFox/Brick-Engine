// =============================================================================
//  GPU.h (Brickgamelibs) - which graphics API and graphics card the game runs on.
//
//      GPU::API()        "OpenGL" or "Vulkan"
//      GPU::Version()    "OpenGL 4.6", "Vulkan 1.3"
//      GPU::Name()       "NVIDIA GeForce RTX 4050 Laptop GPU"
//      GPU::Type()       "discrete GPU", "integrated GPU", "CPU (software)"  ("" if the API doesn't say)
//      GPU::Driver()     driver name / version
//      GPU::IsVulkan(), GPU::IsOpenGL()
//      GPU::Summary()    "OpenGL 4.6 on NVIDIA GeForce RTX 4050 Laptop GPU"
//
//  The answers come from the graphics device the engine is drawing with right now
//  (Graphics/GraphicsDevice.h), so they're what's really in use - not just what
//  Project Settings asked for. Lua: the same names in the GPU table, e.g. GPU.Summary().
// =============================================================================
#pragma once
#include <string>

namespace BE {

struct GPU {
    static std::string API();
    static std::string Version();
    static std::string Name();
    static std::string Type();
    static std::string Driver();
    static bool IsVulkan();
    static bool IsOpenGL();
    static std::string Summary();
};

} // namespace BE
