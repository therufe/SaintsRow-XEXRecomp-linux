#pragma once
// What the Linux platform layer gives the renderer and the host, beyond app/app.h.
#include <cstdint>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

namespace app {

// SDL's required instance extensions plus KHR_surface (VK_EXT_swapchain_colorspace is added by the caller)
std::vector<const char*> VulkanInstanceExtensions();
bool CreateVulkanSurface(VkInstance instance, VkSurfaceKHR* surface);
// the window's client size in pixels
void ClientSize(uint32_t& width, uint32_t& height);
bool Focused();
void Quit();

struct HdrState {
    bool enabled = false;
    float paper_nits = 200.0f;
    float peak_nits = 1000.0f;
};
// the window's HDR state as the event loop last saw it
HdrState Hdr();

// the process command line, for GetCommandLineW and platform code
int ArgCount();
std::string Arg(int index);

}  // namespace app
