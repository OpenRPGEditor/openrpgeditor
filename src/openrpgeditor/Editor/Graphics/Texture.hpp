#pragma once

#include "Editor/Graphics/GpuTexture.hpp"

#include "imgui.h"

#include <memory>
#include <string_view>

class Texture {
  friend class ResourceManager;

public:
  enum FilterType {
    Nearest,
    Linear,
  };
  Texture() = default;

  [[nodiscard]] void* get() const { return m_texture ? m_texture->textureId() : nullptr; }
  [[nodiscard]] GpuTexture* gpuTexture() const { return m_texture.get(); }
  [[nodiscard]] int width() const { return m_texture ? m_texture->width() : 0; }
  [[nodiscard]] int height() const { return m_texture ? m_texture->height() : 0; }

  operator bool() const { return m_texture && m_texture->isValid(); }
  operator ImTextureRef() const { return ImTextureRef(get()); }

  void invalidate() { m_texture.reset(); }

  void setFilter(FilterType filterType);

private:
  explicit Texture(std::string_view filename, int hue = 0);
  std::shared_ptr<GpuTexture> m_texture;
};
