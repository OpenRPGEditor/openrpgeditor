#pragma once

#include <SDL3/SDL_gpu.h>

#include <memory>

class Renderer;

/**
 * A texture on the GPU along with the sampler it should be read with.
 *
 * Destroying it retires the texture to the renderer, which releases it once the current frame has been rendered since
 * ImGui may still be referring to it. If the renderer goes first the texture is released along with it.
 */
class GpuTexture {
public:
  enum class Format {
    RGBA8,
    BGRA8,
  };

  enum class Filter {
    Nearest,
    Linear,
  };

  // What's sampled outside the texture, past a texture coordinate of 0 or 1
  enum class Wrap {
    // The texture again, so a quad with coordinates past 1 tiles it
    Repeat,
    // Its edge pixels
    Clamp,
  };

  GpuTexture(Renderer& renderer, int width, int height, Format format = Format::RGBA8, bool renderTarget = false);
  ~GpuTexture();

  GpuTexture(const GpuTexture&) = delete;
  GpuTexture& operator=(const GpuTexture&) = delete;

  [[nodiscard]] bool isValid() const { return m_binding->texture != nullptr; }
  [[nodiscard]] SDL_GPUTexture* handle() const { return m_binding->texture; }
  [[nodiscard]] int width() const { return m_width; }
  [[nodiscard]] int height() const { return m_height; }
  [[nodiscard]] bool isRenderTarget() const { return m_renderTarget; }

  [[nodiscard]] Filter filter() const { return m_filter; }
  void setFilter(Filter filter);

  [[nodiscard]] Wrap wrap() const { return m_wrap; }
  void setWrap(Wrap wrap);

  [[nodiscard]] const SDL_GPUTextureSamplerBinding& binding() const { return *m_binding; }

  /**
   * ImGui identifies textures by a pointer to their binding, so it samples them the same way we do.
   */
  [[nodiscard]] void* textureId() const { return m_binding.get(); }

  /**
   * Replaces the entire contents of the texture, @p pixels must be tightly packed in the texture's format.
   */
  void upload(const void* pixels);

private:
  friend class Renderer;
  void release();

  Renderer* m_renderer{nullptr};
  std::unique_ptr<SDL_GPUTextureSamplerBinding> m_binding{std::make_unique<SDL_GPUTextureSamplerBinding>()};
  int m_width{0};
  int m_height{0};
  bool m_renderTarget{false};
  Filter m_filter{Filter::Linear};
  Wrap m_wrap{Wrap::Repeat};
};
