// Which renderer draws on Linux: the Vulkan one. The check is the Windows build's VulkanUsable, on the device the
// renderer would pick.
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/vulkan_api.h"
#include "kernel/kernel.h"
#include "linux/win32_shim.h"

namespace gpu {

namespace {

struct Check {
    bool ok = false;
    std::string found;
};

Check CheckVulkan() {
    Check c;
    VkInstance instance = LoadVulkan() ? CreateVulkanInstance() : VK_NULL_HANDLE;
    if (!instance) {
        c.found = "no Vulkan 1.3";
        return c;
    }
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(instance, &n, nullptr);
    std::vector<VkPhysicalDevice> devices(n);
    vkEnumeratePhysicalDevices(instance, &n, devices.data());
    int best = -1;
    for (VkPhysicalDevice pd : devices) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(pd, &p);
        std::string missing;
        bool usable = VulkanUsable(pd, missing);
        int rank = VulkanDeviceRank(p.deviceType);
        if ((usable && !c.ok) || (usable == c.ok && rank > best)) {
            best = rank;
            c.ok = usable;
            char text[256];
            std::snprintf(text, sizeof(text), "%s, Vulkan %u.%u%s%s", p.deviceName, VK_API_VERSION_MAJOR(p.apiVersion),
                          VK_API_VERSION_MINOR(p.apiVersion), usable ? "" : ", lacks ", missing.c_str());
            c.found = text;
        }
    }
    if (devices.empty()) c.found = "no Vulkan device";
    vkDestroyInstance(instance, nullptr);
    return c;
}

const Check& Checked(app::Renderer r) {
    static Check checks[3];
    static std::once_flag done[3];
    std::call_once(done[uint32_t(r)], [r] {
        if (r == app::Renderer::Vulkan) checks[uint32_t(r)] = CheckVulkan();
        else checks[uint32_t(r)].found = "Direct3D is not built on Linux";
    });
    return checks[uint32_t(r)];
}

}  // namespace

bool Supported(app::Renderer r) { return Checked(r).ok; }

void LogSupport() {
    for (app::Renderer r : {app::Renderer::D3D12, app::Renderer::D3D11, app::Renderer::Vulkan}) {
        const Check& c = Checked(r);
        LOGR("Renderer: %s %s (%s)", app::RendererName(r), c.ok ? "supported" : "not supported", c.found.c_str());
    }
}

app::Renderer Renderer(app::Renderer setting) {
    if (setting == app::Renderer::Vulkan) return setting;
    // Direct3D is not built here: a Windows settings file naming it still runs on Vulkan
    static bool logged = false;
    if (!logged) {
        logged = true;
        LOGR("Renderer: %s is not built on Linux, Vulkan draws", app::RendererName(setting));
    }
    return app::Renderer::Vulkan;
}

std::unique_ptr<Backend> CreateBackend() { return nullptr; }
std::unique_ptr<Backend> CreateD3D11Backend() { return nullptr; }

std::unique_ptr<Backend> CreateRenderer(app::Renderer setting) {
    switch (Renderer(setting)) {
        case app::Renderer::Vulkan: return CreateVulkanBackend();
        default: return nullptr;
    }
}

void NoRenderer() {
    LOGE("Renderer: none could be started");
    MessageBoxW(nullptr, L"No Vulkan 1.3 renderer could be started. Update your graphics driver.", app::kGame.short_title,
                MB_ICONERROR | MB_TOPMOST);
    kernel::Shutdown(1);
}

}  // namespace gpu
