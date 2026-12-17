#include "render/shading_rate.h"

#include "base/log.h"
#include "platform/render_scale.h"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#if GT3R_SHADING_RATE
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

// SDL's switch (cmake/patches/sdl-gt3r-shading-rate.patch).
extern "C" {
bool SDL_GT3R_GPUVulkanHasShadingRate(SDL_GPUDevice* device);
}
#endif

namespace gt3r::render::shading_rate {

namespace {

bool g_device = false;
const char* g_why = "not in this build";

// GT3R_VRS: 0 off, 1 on; unset, phones and tablets only.
bool wanted() {
    static const bool on = [] {
        const char* e = SDL_getenv("GT3R_VRS");
        if (e && (*e == '0' || *e == '1')) return *e == '1';
        return platform::is_mobile();
    }();
    return on;
}

#if GT3R_SHADING_RATE
SDL_GPUVulkanOptions g_options{};
#endif

} // namespace

bool built() {
#if GT3R_SHADING_RATE
    return true;
#else
    return false;
#endif
}

bool prepare_device(SDL_PropertiesID props) {
#if GT3R_SHADING_RATE
    if (!wanted()) return false;
    SDL_SetBooleanProperty(props, "SDL.gpu.device.create.gt3r.shading_rate", true);
    // The extension needs Vulkan 1.2 (VK_KHR_create_renderpass2): asked for here unless the options already ask for a
    // version (ray queries ask for 1.2, DLSS for 1.3).
    if (!SDL_GetPointerProperty(props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_OPTIONS_POINTER, nullptr)) {
        g_options = {};
        g_options.vulkan_api_version = VK_API_VERSION_1_2;
        SDL_SetPointerProperty(props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_OPTIONS_POINTER, &g_options);
        return true;
    }
    return false;
#else
    (void)props;
    return false;
#endif
}

void device_created(SDL_GPUDevice* device) {
    g_device = false;
#if GT3R_SHADING_RATE
    if (!wanted()) {
        g_why = "off (GT3R_VRS=0, or a desktop without GT3R_VRS=1)";
    } else if (!device) {
        g_why = "no device";
    } else if (std::strcmp(SDL_GetGPUDeviceDriver(device), "vulkan") != 0) {
        g_why = "needs Vulkan";
    } else {
        g_device = SDL_GT3R_GPUVulkanHasShadingRate(device);
        if (!g_device) g_why = "this GPU has no VK_KHR_fragment_shading_rate";
    }
    LOG_INFO("Variable rate shading: %s", g_device ? "on (VK_KHR_fragment_shading_rate, 2 x 2 where the picture is flat)" : g_why);
#else
    (void)device;
#endif
}

bool available() { return g_device; }

void set_pipeline_rate(SDL_PropertiesID props, int w, int h) {
    if (w * h <= 1) return;
    SDL_SetNumberProperty(props, "SDL.gpu.graphicspipeline.create.gt3r.shading_rate_width", w);
    SDL_SetNumberProperty(props, "SDL.gpu.graphicspipeline.create.gt3r.shading_rate_height", h);
}

int tile_size() {
    static const int t = [] {
        const char* e = SDL_getenv("GT3R_VRS_TILE");
        const int v = e ? std::atoi(e) : 16;
        return std::clamp(v, 8, 64) & ~1;
    }();
    return t;
}

float threshold() {
    static const float t = [] {
        const char* e = SDL_getenv("GT3R_VRS_THRESHOLD");
        const float v = e ? float(std::atof(e)) : 2.0f;
        return std::clamp(v, 0.0f, 64.0f);
    }();
    return t;
}

} // namespace gt3r::render::shading_rate
