#pragma once

#include "OREMath/Color.hpp"
#include "OREMath/Rect.hpp"

#include <SDL3/SDL_gpu.h>
#include <SDL3_shadercross/SDL_shadercross.h>

#include <unordered_map>
#include <utility>
#include <vector>

/**
 * Owns the SDL_GPU device and provides the small set of 2D drawing operations the editor needs to compose textures
 * (filled rects and textured quads with arbitrary blending) on top of it.
 *
 * Drawing into a texture is done between beginTarget() and endTarget(). Draws are batched and submitted to the GPU
 * when the target is ended, or when a nested target is started.
 */
class Renderer {
public:
  enum class Filter {
    Nearest,
    Linear,
  };

  enum class PixelFormat {
    RGBA8,
    BGRA8,
  };

  explicit Renderer(SDL_Window* window);
  ~Renderer();

  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;

  [[nodiscard]] bool isValid() const { return m_device != nullptr; }
  [[nodiscard]] SDL_GPUDevice* device() const { return m_device; }
  [[nodiscard]] SDL_GPUTextureFormat swapchainFormat() const;

  SDL_GPUTexture* createTexture(int width, int height, PixelFormat format = PixelFormat::RGBA8, bool renderTarget = false);
  void uploadTexture(SDL_GPUTexture* texture, const void* pixels);
  void releaseTexture(SDL_GPUTexture* texture);

  void setTextureFilter(SDL_GPUTexture* texture, Filter filter);
  [[nodiscard]] Filter textureFilter(SDL_GPUTexture* texture) const;
  [[nodiscard]] SDL_GPUSampler* textureSampler(SDL_GPUTexture* texture) const;
  [[nodiscard]] int textureWidth(SDL_GPUTexture* texture) const;
  [[nodiscard]] int textureHeight(SDL_GPUTexture* texture) const;

  void beginTarget(SDL_GPUTexture* target);
  void endTarget();
  [[nodiscard]] SDL_GPUTexture* currentTarget() const { return m_targets.empty() ? nullptr : m_targets.back().texture; }

  void setBlendState(const SDL_GPUColorTargetBlendState& blendState) { m_blendState = blendState; }
  [[nodiscard]] const SDL_GPUColorTargetBlendState& blendState() const { return m_blendState; }

  void clear(const Color& color = Color(0, 0, 0, 0));
  void fillRect(const RectF& rect, const Color& color);
  void drawTexture(SDL_GPUTexture* texture, const RectF& source, const RectF& target, const Color& tint = Color(255, 255, 255));
  void drawTextureTiled(SDL_GPUTexture* texture, const RectF& source, const RectF& target);

  static SDL_GPUColorTargetBlendState alphaBlend();
  static SDL_GPUColorTargetBlendState customBlend(SDL_GPUBlendFactor srcFactor, SDL_GPUBlendFactor dstFactor, SDL_GPUBlendOp op = SDL_GPU_BLENDOP_ADD);

private:
  struct Vertex {
    float x;
    float y;
    float u;
    float v;
    uint32_t color;
  };

  struct DrawCommand {
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUTexture* texture;
    uint32_t firstVertex;
    uint32_t vertexCount;
  };

  struct Target {
    SDL_GPUTexture* texture;
    std::vector<Vertex> vertices;
    std::vector<DrawCommand> commands;
    bool clear{false};
    SDL_FColor clearColor{};
  };

  struct TextureInfo {
    int width;
    int height;
    Filter filter;
  };

  SDL_GPUShader* createShader(const uint8_t* spirv, size_t size, SDL_ShaderCross_ShaderStage stage);
  bool createShaders();
  SDL_GPUGraphicsPipeline* pipelineFor(const SDL_GPUColorTargetBlendState& blendState);
  void addQuad(SDL_GPUTexture* texture, const RectF& rect, float u0, float v0, float u1, float v1, uint32_t color);
  void flush(Target& target);

  SDL_Window* m_window{nullptr};
  SDL_GPUDevice* m_device{nullptr};
  SDL_GPUShader* m_vertexShader{nullptr};
  SDL_GPUShader* m_fragmentShader{nullptr};
  SDL_GPUSampler* m_nearestSampler{nullptr};
  SDL_GPUSampler* m_linearSampler{nullptr};
  SDL_GPUTexture* m_whiteTexture{nullptr};

  std::vector<std::pair<SDL_GPUColorTargetBlendState, SDL_GPUGraphicsPipeline*>> m_pipelines;
  std::unordered_map<SDL_GPUTexture*, TextureInfo> m_textures;
  std::vector<Target> m_targets;
  SDL_GPUColorTargetBlendState m_blendState{alphaBlend()};
};
