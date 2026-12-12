#pragma once

#include <SDL3/SDL_gpu.h>

struct ImDrawData;

/**
 * ImGui's renderer backend for the editor, on SDL_GPU. Derived from Dear ImGui's imgui_impl_sdlgpu3 (MIT), tailored to
 * the editor.
 *
 *   - Each viewport has buffers of its own, so drawing one window doesn't overwrite the buffers of another that's still
 *     being drawn by the GPU.
 *   - Each window is drawn at the size its swapchain really is, which is its framebuffer scale times its size: the
 *     pixel density of the monitor it's on.
 *   - Windows whose swapchains differ in format each get a pipeline for theirs.
 *   - Textures are bound as ImTextureID = SDL_GPUTextureSamplerBinding*, so each texture brings its own sampler. A draw
 *     callback can still change the sampler through ImGuiRenderer::RenderState.
 */
namespace ImGuiRenderer {

// What draw callbacks get in ImGuiPlatformIO::Renderer_RenderState while a viewport is drawn
struct RenderState {
  SDL_GPUDevice* device{nullptr};
  // Bilinear, what ImGui's own textures are drawn with
  SDL_GPUSampler* defaultSampler{nullptr};
  // What the following draws use, in place of the textures' own, if it isn't the default one
  SDL_GPUSampler* sampler{nullptr};
};

bool init(SDL_GPUDevice* device, SDL_Window* mainWindow);
void shutdown();
void newFrame();

// Uploads the textures ImGui changed and the viewport's vertices. Called before the render pass.
void prepareDrawData(ImDrawData* drawData, SDL_GPUCommandBuffer* commandBuffer);
// Draws the viewport into the render pass, whose target is the swapchain texture of the given format
void renderDrawData(ImDrawData* drawData, SDL_GPUCommandBuffer* commandBuffer, SDL_GPURenderPass* renderPass, SDL_GPUTextureFormat targetFormat);

} // namespace ImGuiRenderer
