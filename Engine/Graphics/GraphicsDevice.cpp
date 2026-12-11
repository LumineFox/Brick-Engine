#include "Graphics/GraphicsDevice.h"
#include "Graphics/OpenGLDevice.h"
#include "Graphics/VulkanGLDevice.h"

namespace BE {

const char* BackendName(GraphicsBackend backend)
{
    return backend == GraphicsBackend::Vulkan ? "Vulkan" : "OpenGL";
}

static GraphicsDevice* g_active = nullptr;
GraphicsDevice* GraphicsDevice::Active()               { return g_active; }
void GraphicsDevice::SetActive(GraphicsDevice* device) { g_active = device; }

std::unique_ptr<GraphicsDevice> GraphicsDevice::Create(GraphicsBackend backend)
{
    if (backend == GraphicsBackend::Vulkan) return std::make_unique<VulkanGLDevice>();   // the engine renderer on Vulkan
    return std::make_unique<OpenGLDevice>();
}

} // namespace BE
