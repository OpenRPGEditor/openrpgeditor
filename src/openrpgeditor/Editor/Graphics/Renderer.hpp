#pragma once

#include "Editor/Graphics/GpuBuffer.hpp"
#include "Editor/Graphics/GpuTexture.hpp"
#include "Editor/Graphics/Shader.hpp"
#include "OREMath/Color.hpp"
#include "OREMath/Rect.hpp"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

/**
 * Owns the SDL_GPU device and provides the small set of 2D drawing operations the editor needs to compose textures
 * (filled rects and textured quads with arbitrary blending) on top of it.
 *
 * The renderer isn't tied to a window, windows claim themselves on its device to present to it.
 *
 * Drawing into a texture is done between beginTarget() and endTarget(). Draws are batched and submitted to the GPU
 * when the target is ended, or when a nested target is started.
 */
class Renderer {
public:
  Renderer();
  ~Renderer();

  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;

  [[nodiscard]] bool isValid() const { return m_device != nullptr; }
  [[nodiscard]] SDL_GPUDevice* device() const { return m_device; }
  [[nodiscard]] SDL_GPUSampler* sampler(GpuTexture::Filter filter, GpuTexture::Wrap wrap = GpuTexture::Wrap::Repeat) const;

  void beginTarget(GpuTexture& target);
  void endTarget();
  [[nodiscard]] GpuTexture* currentTarget() const { return m_targets.empty() ? nullptr : m_targets.back().texture; }

  /**
   * Submits everything that's been drawn so far, for when the GPU needs to catch up before the next step.
   */
  void flushTargets();

  /**
   * Called once the frame has been submitted, releases textures that were destroyed during it.
   */
  void endFrame();

  void setBlendState(const SDL_GPUColorTargetBlendState& blendState) { m_blendState = blendState; }
  [[nodiscard]] const SDL_GPUColorTargetBlendState& blendState() const { return m_blendState; }

  void clear(const Color& color = Color(0, 0, 0, 0));
  void fillRect(const RectF& rect, const Color& color);
  void drawTexture(const GpuTexture& texture, const RectF& source, const RectF& target, const Color& tint = Color(255, 255, 255));
  void drawTextureTiled(const GpuTexture& texture, const RectF& source, const RectF& target);

  static SDL_GPUColorTargetBlendState alphaBlend();
  static SDL_GPUColorTargetBlendState customBlend(SDL_GPUBlendFactor srcFactor, SDL_GPUBlendFactor dstFactor, SDL_GPUBlendOp op = SDL_GPU_BLENDOP_ADD);

private:
  friend class GpuTexture;

  struct Vertex {
    float x;
    float y;
    float u;
    float v;
    uint32_t color;
  };

  struct DrawCommand {
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUTextureSamplerBinding binding;
    uint32_t firstVertex;
    uint32_t vertexCount;
  };

  struct Target {
    GpuTexture* texture;
    std::vector<Vertex> vertices;
    std::vector<DrawCommand> commands;
    bool clear{false};
    SDL_FColor clearColor{};
  };

  void addTexture(GpuTexture* texture);
  void retireTexture(GpuTexture* texture, std::unique_ptr<SDL_GPUTextureSamplerBinding> binding);

  SDL_GPUGraphicsPipeline* pipelineFor(const SDL_GPUColorTargetBlendState& blendState);
  void addQuad(const GpuTexture& texture, const RectF& rect, float u0, float v0, float u1, float v1, uint32_t color);
  void flush(Target& target);

  SDL_GPUDevice* m_device{nullptr};
  std::unique_ptr<Shader> m_vertexShader;
  std::unique_ptr<Shader> m_fragmentShader;
  std::unique_ptr<GpuBuffer> m_vertexBuffer;
  // By filter, then wrap
  std::array<std::array<SDL_GPUSampler*, 2>, 2> m_samplers{};
  std::unique_ptr<GpuTexture> m_whiteTexture;

  std::vector<std::pair<SDL_GPUColorTargetBlendState, SDL_GPUGraphicsPipeline*>> m_pipelines;
  std::unordered_set<GpuTexture*> m_textures;
  std::vector<std::unique_ptr<SDL_GPUTextureSamplerBinding>> m_retiredTextures;
  std::vector<Target> m_targets;
  SDL_GPUColorTargetBlendState m_blendState{alphaBlend()};
};
