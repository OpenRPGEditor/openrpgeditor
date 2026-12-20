#pragma once

#include "glacier/Glacier.hpp"

namespace editor {
inline void paintCheckerboard(glacier::render::Renderer& renderer, glacier::Rect bounds, glacier::Rect view) {
  using namespace glacier;
  static const Image pattern = [] {
    std::vector<std::uint8_t> pixels(512 * 512 * 4, 255);
    for (int y = 0; y < 512; ++y)
      for (int x = 0; x < 512; ++x)
        if ((x / 16 + y / 16) % 2 == 0)
          std::fill_n(pixels.begin() + (y * 512 + x) * 4, 3, 220);
    return Image::fromRGBA8(512, 512, pixels).withFilter(render::TextureFilter::Nearest);
  }();
  const auto start = [](float origin, float edge) { return origin + util::max(0.f, std::floor((edge - origin) / 512.f)) * 512.f; };
  for (float y = start(bounds.y, view.y); y < util::min(bounds.bottom(), view.bottom()); y += 512)
    for (float x = start(bounds.x, view.x); x < util::min(bounds.right(), view.right()); x += 512) {
      const float w = util::min(512.f, bounds.right() - x);
      const float h = util::min(512.f, bounds.bottom() - y);
      renderer.drawImageRegion({x, y, w, h}, pattern, {0, 0, w / 512, h / 512});
    }
}
} // namespace editor
