#include "Editor/Graphics/ParallaxTexture.hpp"

#include "Editor/Project/ResourceManager.hpp"

#include <cmath>

namespace {
// The game's frame rate, which its scroll speeds are per frame of
constexpr float GameFramesPerSecond = 60.f;
} // namespace

void ParallaxTexture::setName(const std::string_view name) {
  if (name == m_name && m_texture) {
    return;
  }
  m_name = name;
  m_zero = name.starts_with('!');
  m_offset = {0.f, 0.f};
  m_texture = name.empty() ? Texture() : ResourceManager::instance()->loadParallaxImage(name);
}

void ParallaxTexture::setScroll(const int x, const int y) {
  m_scrollX = x;
  m_scrollY = y;
}

void ParallaxTexture::setLoop(const bool x, const bool y) {
  if (!x) {
    m_offset.x = 0.f;
  }
  if (!y) {
    m_offset.y = 0.f;
  }
  m_loopX = x;
  m_loopY = y;
}

void ParallaxTexture::setScrolling(const bool scrolling) {
  m_scrolling = scrolling;
  if (!scrolling) {
    m_offset = {0.f, 0.f};
  }
}

void ParallaxTexture::update(const float deltaTime) {
  if (!m_scrolling || !m_texture) {
    return;
  }
  // Game_Map moves a looping parallax by speed / tile width / 2 tiles a frame, and draws it from that many tiles times
  // the tile width, halved unless it moves with the map: speed / 2 or speed / 4 pixels a frame
  const float pixelsPerSpeed = (m_zero ? 0.5f : 0.25f) * GameFramesPerSecond * deltaTime;
  const auto advance = [&](float& offset, const bool loop, const int speed, const int size) {
    if (loop && size > 0) {
      offset = std::fmod(offset + speed * pixelsPerSpeed, static_cast<float>(size));
    }
  };
  advance(m_offset.x, m_loopX, m_scrollX, m_texture.width());
  advance(m_offset.y, m_loopY, m_scrollY, m_texture.height());
}

void ParallaxTexture::draw(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, const float scale) const {
  if (!m_texture || m_texture.width() <= 0 || m_texture.height() <= 0 || scale <= 0.f) {
    return;
  }
  // Tiled across the map by its sampler
  if (GpuTexture* texture = m_texture.gpuTexture(); texture->wrap() != GpuTexture::Wrap::Repeat) {
    texture->setWrap(GpuTexture::Wrap::Repeat);
  }
  // The image starts at the map's top left, moved along by how far it's scrolled, and repeats across the rest
  const ImVec2 size{static_cast<float>(m_texture.width()), static_cast<float>(m_texture.height())};
  const ImVec2 uv0{m_offset.x / size.x, m_offset.y / size.y};
  const ImVec2 uv1{uv0.x + (max.x - min.x) / scale / size.x, uv0.y + (max.y - min.y) / scale / size.y};
  drawList->AddImage(m_texture, min, max, uv0, uv1);
}
