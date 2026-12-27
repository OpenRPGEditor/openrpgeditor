#pragma once

#include "Editor/Graphics/CheckerboardPattern.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace editor {
inline void paintCheckerboard(glacier::render::Renderer& renderer, glacier::Rect bounds, glacier::Rect view, float squareSize = checkerboard::SIZE) {
  static const glacier::Image pattern = [] {
    std::vector<std::uint8_t> pixels(std::size_t{512} * 512U * 4U, checkerboard::WHITE);
    for (int y = 0; y < 512; ++y) {
      for (int x = 0; x < 512; ++x) {
        if (((x / checkerboard::SIZE) + (y / checkerboard::SIZE)) % 2 == 0) {
          std::fill_n(pixels.begin() + (static_cast<std::ptrdiff_t>((y * 512) + x) * 4), 3, checkerboard::GRAY);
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
