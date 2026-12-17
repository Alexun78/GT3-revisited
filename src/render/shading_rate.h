#pragma once

// Variable rate shading of the Full passes at the picture's size (CinemaPass: the temporal upscaler, the sharpening and
// the composite). On a Vulkan device with VK_KHR_fragment_shading_rate, a pipeline can run its fragment shader once for
// 2 x 2 pixels; CinemaPass draws those passes as a grid of tiles, each tile with the full rate or the coarse one, chosen
// per frame on the GPU from the scene's picture (cinema_vrs_class.frag): a tile is shaded coarsely only where no two
// neighbouring pixels of the scene differ by more than the threshold once tone mapped, in this frame and the frames
// before it, so the 2 x 2 blocks stay within a level or two of the full-rate picture (the sky, flat road, dark areas,
// what the motion blur smooths).
//
// SDL is asked for the extension through cmake/patches/sdl-gt3r-shading-rate.patch (GT3R_VULKAN_EXT and Android builds).
// Other builds, devices without it, Metal and OpenGL ES: available() is false and the passes draw one full-screen
// triangle as before.
//
// Off by default: GT3R_VRS=1 turns it on (on an Adreno 840 the tiles' cost and what the coarse tiles save about cancel
// out in a race, docs/dev/MODERN_RENDERING.md); off, the device is made exactly as before. GT3R_VRS_THRESHOLD (levels of
// 255, default 2) and GT3R_VRS_TILE (pixels, 8 to 64, default 32) are for experiments.

#include <SDL3/SDL_gpu.h>

namespace gt3r::render::shading_rate {

// Whether the build can ask for it (SDL patched).
bool built();

// Device creation (GpuContext::open): asks SDL for the extension when wanted, and for Vulkan 1.2 when nothing asked for
// a Vulkan version (SDL_GPUVulkanOptions, kept here until creation). Returns whether it set the options.
bool prepare_device(SDL_PropertiesID props);
// After: whether the device has it.
void device_created(SDL_GPUDevice* device);

// The device has it and it is wanted.
bool available();

// A pipeline's properties for a fragment shading rate of w x h (1, 2 or 4); 1 x 1 sets nothing.
void set_pipeline_rate(SDL_PropertiesID props, int w, int h);

// The tile size in pixels and the threshold (levels of 255) for CinemaPass.
int tile_size();
float threshold();

} // namespace gt3r::render::shading_rate
