#pragma once

#include "glacier/Glacier.hpp"

namespace editor {
inline void paintCheckerboard(glacier::render::Renderer& renderer, glacier::Rect bounds, glacier::Rect view, float squareSize = 16.f) {
  static const glacier::Image pattern = [] {
    std::vector<std::uint8_t> pixels(512 * 512 * 4, 255);
    for (int y = 0; y < 512; ++y) {
      for (int x = 0; x < 512; ++x) {
        if ((x / 16 + y / 16) % 2 == 0) {
          std::fill_n(pixels.begin() + (y * 512 + x) * 4, 3, 220);
        }
      }
    }

    return glacier::Image::fromRGBA8(512, 512, pixels).withFilter(glacier::render::TextureFilter::Nearest);
  }();
  const float period = glacier::util::max(1.f, squareSize * 32);
  const auto start = [period](float origin, float edge) {
    return origin + glacier::util::max(0.f, std::floor((edge - origin) / period)) * period;
  };

  for (float y = start(bounds.y, view.y); y < glacier::util::min(bounds.bottom(), view.bottom()); y += period) {
    for (float x = start(bounds.x, view.x); x < glacier::util::min(bounds.right(), view.right()); x += period) {
      const float w = glacier::util::min(period, bounds.right() - x);
      const float h = glacier::util::min(period, bounds.bottom() - y);
      renderer.drawImageRegion({x, y, w, h}, pattern, {0, 0, w / period, h / period});
    }
  }
}
} // namespace editor
