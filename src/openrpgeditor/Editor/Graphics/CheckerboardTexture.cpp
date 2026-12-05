#include "Editor/Graphics/CheckerboardTexture.hpp"
#include "Editor/Application.hpp"

#include <vector>

CheckerboardTexture::CheckerboardTexture(const int width, const int height, const CellSizes cellSize, const uint8_t evenColor, const uint8_t oddColor)
: m_width(width)
, m_height(height)
, m_pendingWidth(width)
, m_pendingHeight(height)
, m_cellSize(cellSize)
, m_evenColor(evenColor)
, m_oddColor(oddColor) {}

CheckerboardTexture::CheckerboardTexture(const CheckerboardTexture& other) {
  m_width = other.m_width;
  m_height = other.m_height;
  m_pendingWidth = other.m_pendingWidth;
  m_pendingHeight = other.m_pendingHeight;
  m_cellSize = other.m_cellSize;
  m_evenColor = other.m_evenColor;
  m_oddColor = other.m_oddColor;
  m_texture = other.m_texture;
  other.m_texture = nullptr;
}

CheckerboardTexture& CheckerboardTexture::operator=(const CheckerboardTexture& other) {
  m_width = other.m_width;
  m_height = other.m_height;
  m_pendingWidth = other.m_pendingWidth;
  m_pendingHeight = other.m_pendingHeight;
  m_texture = other.m_texture;
  m_cellSize = other.m_cellSize;
  m_evenColor = other.m_evenColor;
  m_oddColor = other.m_oddColor;
  m_texture = other.m_texture;
  other.m_texture = nullptr;
  return *this;
}

void CheckerboardTexture::setWidth(const int width) {
  if (width == m_width) {
    return;
  }
  m_pendingWidth = width;
  m_workDone = false;
}

void CheckerboardTexture::setHeight(const int height) {
  if (height == m_height) {
    return;
  }
  m_pendingHeight = height;
  m_workDone = false;
}

void CheckerboardTexture::setSize(const int width, const int height) {
  if (width == m_width && m_height == height) {
    return;
  }
  m_pendingWidth = width;
  m_pendingHeight = height;
  m_workDone = false;
}

void CheckerboardTexture::update() const {
  if (m_workDone) {
    if (!m_workTexture) {
      return;
    }
    if (m_frameDelay > 0) {
      m_frameDelay--;
    }
    if (m_texture != m_workTexture && m_frameDelay <= 0) {
      App::APP->getWindow()->getRenderer()->releaseTexture(static_cast<SDL_GPUTexture*>(m_texture));
      m_texture = m_workTexture;
      m_workTexture = nullptr;
      m_width = m_pendingWidth;
      m_height = m_pendingHeight;
      m_frameDelay = 0;
    }
    return;
  }
  auto* renderer = App::APP->getWindow()->getRenderer();
  if (!m_checkerTexture) {
    m_checkerSize = static_cast<int>(m_cellSize) * 2;
    const uint8_t colors[2]{m_oddColor, m_evenColor};
    std::vector<uint8_t> data(m_checkerSize * m_checkerSize * 4);
    for (int y = 0; y < m_checkerSize * 4; y += 4) {
      for (int x = 0; x < m_checkerSize * 4; x += 4) {
        const uint8_t c = colors[y / static_cast<int>(m_cellSize) % 2 ^ x / static_cast<int>(m_cellSize) % 2];
        data[(y * m_checkerSize + x) + 0] = c;
        data[(y * m_checkerSize + x) + 1] = c;
        data[(y * m_checkerSize + x) + 2] = c;
        data[(y * m_checkerSize + x) + 3] = static_cast<uint8_t>(255);
      }
    }
    m_checkerTexture = renderer->createTexture(m_checkerSize, m_checkerSize);
    renderer->uploadTexture(static_cast<SDL_GPUTexture*>(m_checkerTexture), data.data());
  }

  m_workTexture = renderer->createTexture(m_pendingWidth, m_pendingHeight, Renderer::PixelFormat::RGBA8, true);
  renderer->beginTarget(static_cast<SDL_GPUTexture*>(m_workTexture));
  renderer->drawTextureTiled(static_cast<SDL_GPUTexture*>(m_checkerTexture), RectF(0, 0, m_checkerSize, m_checkerSize), RectF(0, 0, m_pendingWidth, m_pendingHeight));
  renderer->endTarget();
  m_workDone = true;
  if (m_texture == nullptr) {
    m_texture = m_workTexture;
    m_workTexture = nullptr;
    m_width = m_pendingWidth;
    m_height = m_pendingHeight;
  } else {
    m_frameDelay = 1;
  }
}

CheckerboardTexture::~CheckerboardTexture() {
  App::APP->getWindow()->getRenderer()->releaseTexture(static_cast<SDL_GPUTexture*>(m_texture));
  m_texture = nullptr;
}