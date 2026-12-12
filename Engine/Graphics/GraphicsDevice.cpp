#include "Graphics/GraphicsDevice.h"
#include "Graphics/OpenGLDevice.h"
#include "Graphics/VulkanGLDevice.h"
#include "Platform/Platform.h"
#include <chrono>

namespace BE {

const char* BackendName(GraphicsBackend backend)
{
    return backend == GraphicsBackend::Vulkan ? "Vulkan" : "OpenGL";
}

static GraphicsDevice* g_active = nullptr;
GraphicsDevice* GraphicsDevice::Active()               { return g_active; }
void GraphicsDevice::SetActive(GraphicsDevice* device) { g_active = device; }

static bool g_vsync = true;
static int  g_frameLimit = 0;

void GraphicsDevice::ApplyVSync(bool on)
{
    g_vsync = on;
    if (g_active) g_active->SetVSync(on);
}
bool GraphicsDevice::VSyncOn()                  { return g_vsync; }
void GraphicsDevice::SetFrameRateLimit(int fps) { g_frameLimit = fps < 0 ? 0 : (fps > 1000 ? 1000 : fps); }
int  GraphicsDevice::FrameRateLimit()           { return g_frameLimit; }

void GraphicsDevice::WaitForNextFrame(bool limitNow)
{
    using Clock = std::chrono::steady_clock;
    static Clock::time_point next = Clock::now();
    const Clock::time_point now = Clock::now();
    const int fps = g_frameLimit;
    if (!limitNow || fps <= 0) { next = now; return; }
    const Clock::duration frame = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fps));
    next += frame;
    if (next < now - frame) next = now;        // a slow frame: carry on from now instead of rushing to catch up
    const double wait = std::chrono::duration<double>(next - now).count();
    if (wait > 0.002) Platform::SleepSeconds(wait - 0.0015);
    while (Clock::now() < next) {}             // the last moment: wait exactly
}

std::unique_ptr<GraphicsDevice> GraphicsDevice::Create(GraphicsBackend backend)
{
    if (backend == GraphicsBackend::Vulkan) return std::make_unique<VulkanGLDevice>();   // the engine renderer on Vulkan
    return std::make_unique<OpenGLDevice>();
}

} // namespace BE
