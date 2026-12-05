#pragma once

#include "Editor/Graphics/Texture.hpp"

#include <imgui.h>

#include <memory>

class GameWindowBackground {
public:
  GameWindowBackground() = default;
  GameWindowBackground(const int width, const int height)
  : m_width(width)
  , m_height(height) {}
  void update(int r, int g, int b);

  operator ImTextureRef() const { return ImTextureRef(m_resultTexture ? m_resultTexture->textureId() : nullptr); }

  int width() const { return m_width; }
  int height() const { return m_height; }

  void setSize(int width, int height);

private:
  std::unique_ptr<GpuTexture> m_renderTexture;
  std::unique_ptr<GpuTexture> m_resultTexture;
  int m_width{96};
  int m_height{96};
  Texture m_windowTexture;
  bool m_sizeChanged = true;
  bool m_isInitialized = false;
};
