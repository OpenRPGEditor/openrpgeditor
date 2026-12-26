#ifndef ORE_EDITOR_DATABASE_TILE_MARKER_GLOW_HPP
#define ORE_EDITOR_DATABASE_TILE_MARKER_GLOW_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace editor {
class TileMarkerGlow {
public:
  static glacier::Rect source(int index) {
    const int row = index / 4;
    return {.x = static_cast<float>(index % 4) * .25F, .y = static_cast<float>(row) * .2F, .width = .25F, .height = .2F};
  }

  void paint(glacier::render::Renderer& renderer, const glacier::Image& atlas, int index, glacier::Rect bounds, glacier::Color tint) {
    if (atlas.width() < 4 || index < 0 || index >= 20 || bounds.width <= 0) {
      return;
    }

    const auto size = atlas.width() / 4;
    const auto radius = static_cast<unsigned>(std::ceil(glacier::util::clamp(bounds.width * .22F, 3.F, 7.F) * static_cast<float>(size) / bounds.width));
    if (atlas != m_atlas || index != m_index || tint != m_tint || radius != m_radius) {
      m_atlas = atlas;
      m_index = index;
      m_tint = tint;
      m_radius = radius;
      m_glow = trace(atlas, static_cast<unsigned>(index), radius, tint);
    }

    const float margin = bounds.width * static_cast<float>(radius) / static_cast<float>(size);
    renderer.drawImage(bounds.inset(glacier::Margins::uniform(-margin)), m_glow);
    renderer.drawImageRegion(bounds, atlas, source(index));
  }

  // Extract just this SVG glyph before blurring. Otherwise neighbouring
  // symbols in the atlas bleed into the glow at the edges of the cell.
  static glacier::Image trace(const glacier::Image& atlas, unsigned index, unsigned radius, glacier::Color tint) {
    const auto pixels = atlas.rgba8();
    const unsigned size = atlas.width() / 4;
    if (pixels.empty() || size == 0 || size > 1024 || atlas.height() != size * 5 || index >= 20 || radius == 0 || radius > 64) {
      return {};
    }

    const unsigned side = size + (2 * radius);
    const unsigned left = (index % 4) * size;
    const unsigned top = (index / 4) * size;
    std::vector<float> mask(static_cast<size_t>(side) * side);
    for (unsigned row = 0; row < size; ++row) {
      for (unsigned column = 0; column < size; ++column) {
        const auto sourcePixel = ((top + row) * atlas.width()) + left + column;
        mask.at(((row + radius) * side) + column + radius) = static_cast<float>(pixels.subspan((sourcePixel * 4) + 3).front()) / 255.F;
      }
    }

    // Two one-dimensional passes. The high gain keeps a bright rim along
    // the actual ink, including the inner edges of hollow markers.
    std::vector<float> weights(radius + 1);
    float sum = 0;
    for (unsigned offset = 0; offset <= radius; ++offset) {
      const float distance = static_cast<float>(offset) / static_cast<float>(radius);
      const float weight = std::exp(-3.F * distance * distance);
      weights.at(offset) = weight;
      sum += offset == 0 ? weight : 2 * weight;
    }

    std::vector<float> scratch(mask.size());
    for (const unsigned stride : {1U, side}) {
      for (unsigned row = 0; row < side; ++row) {
        for (unsigned column = 0; column < side; ++column) {
          const unsigned position = stride == 1 ? column : row;
          const unsigned pixel = (row * side) + column;
          float value = mask.at(pixel);
          for (unsigned offset = 1; offset <= radius; ++offset) {
            if (position >= offset) {
              value += mask.at(pixel - (offset * stride)) * weights.at(offset);
            }

            if (position + offset < side) {
              value += mask.at(pixel + (offset * stride)) * weights.at(offset);
            }
          }

          scratch.at(pixel) = value / sum;
        }
      }

      mask.swap(scratch);
    }

    std::vector<std::uint8_t> output;
    output.reserve(mask.size() * 4);
    for (const float alpha : mask) {
      auto color = tint;
      color.a *= glacier::util::min(1.F, alpha * 3.8F);
      const auto packed = color.toABGR32();
      for (unsigned shift = 0; shift < 32; shift += 8) {
        output.push_back(static_cast<std::uint8_t>(packed >> shift));
      }
    }

    return glacier::Image::fromRGBA8(side, side, output);
  }

private:
  glacier::Image m_atlas;
  glacier::Image m_glow;
  glacier::Color m_tint;
  unsigned m_radius{};
  int m_index{-1};
};
} // namespace editor

#endif
