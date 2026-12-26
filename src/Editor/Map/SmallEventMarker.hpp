#ifndef ORE_EDITOR_MAP_SMALL_EVENT_MARKER_HPP
#define ORE_EDITOR_MAP_SMALL_EVENT_MARKER_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"

#include "glacier/util/Math.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace editor {
// At overview zoom the actor sprite is hidden. All unselected cells share the
// same pixel-aligned marker, so a single texture replaces six rounded meshes.
class SmallEventMarker {
public:
  void paint(glacier::render::Renderer& renderer, glacier::Rect cell, int tileSize, float opacity = 1.F) {
    const float pixel = renderer.pixelSize();
    const float inset = 4.F * cell.width / static_cast<float>(tileSize);
    const int side = static_cast<int>(std::round((cell.width - (2.F * inset)) / pixel));
    if (side <= 0) {
      return;
    }

    const float radius = glacier::util::min(4.F / pixel, static_cast<float>(side) * .25F);
    if (side != m_side || radius != m_radius) {
      prepare(side, radius);
    }

    const float left = (std::round((cell.x + inset) / pixel) - PADDING) * pixel;
    const float top = (std::round((cell.y + inset) / pixel) - PADDING) * pixel;
    const float extent = static_cast<float>(m_image.width()) * pixel;
    renderer.drawImage({.x = left, .y = top, .width = extent, .height = extent}, m_image, opacity);
  }

private:
  static constexpr int PADDING = 2;
  int m_side{};
  float m_radius{};
  glacier::Image m_image;

  void prepare(int side, float radius) {
    m_side = side;
    m_radius = radius;
    const int size = side + (2 * PADDING);
    const float half = static_cast<float>(side) * .5F;
    const bool detailed = side >= 10;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(size) * size * 4);
    auto out = pixels.begin();
    for (int row = 0; row < size; ++row) {
      for (int column = 0; column < size; ++column) {
        const auto delta = [half](int index) {
          return glacier::util::abs(static_cast<float>(index - PADDING) + .5F - half) - half;
        };
        const float horizontal = delta(column);
        const float vertical = delta(row);
        // Signed distance to the rounded box, in physical pixels. Each rim
        // has one pixel of coverage and blends over the previous rim.
        const float cornerX = glacier::util::max(0.F, horizontal + radius);
        const float cornerY = glacier::util::max(0.F, vertical + radius);
        const float distance = std::sqrt((cornerX * cornerX) + (cornerY * cornerY)) + glacier::util::min(0.F, glacier::util::max(horizontal, vertical) + radius) - radius;
        float alpha = .5F * glacier::util::clamp(.5F - distance, 0.F, 1.F);
        float value = 0;
        for (int ring = detailed ? -2 : -1; ring <= (detailed ? 2 : 0); ++ring) {
          const float coverage = glacier::util::max(0.F, 1.F - glacier::util::abs(distance + static_cast<float>(ring) + .5F));
          const float border = detailed && glacier::util::abs(ring) == 1 ? 128.F : 0.F;
          const float ink = ring == 0 ? 255.F : border;
          value = glacier::util::lerp(value, ink, coverage);
          alpha = glacier::util::lerp(alpha, 1.F, coverage);
        }

        const auto gray = alpha > 0.F ? static_cast<std::uint8_t>(std::round(glacier::util::clamp(value / alpha, 0.F, 255.F))) : std::uint8_t{};
        out = std::fill_n(out, 3, gray);
        *out++ = static_cast<std::uint8_t>(std::round(alpha * 255.F));
      }
    }

    m_image = glacier::Image::fromRGBA8(size, size, pixels).withFilter(glacier::render::TextureFilter::Nearest);
  }
};
} // namespace editor

#endif
