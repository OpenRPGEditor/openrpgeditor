#ifndef ORE_EDITOR_WIDGETS_WINDOW_SKIN_PRIV_HPP
#define ORE_EDITOR_WIDGETS_WINDOW_SKIN_PRIV_HPP

#include <cstddef>

#include "glacier/core/Image.hpp"
#include "glacier/util/Math.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace editor {
// Window.png places the background above its repeating pattern on the left.
using SkinPixel = std::array<int, 4>;

inline SkinPixel blendSkin(const SkinPixel& back, const SkinPixel& front) {
  const int base = back.back() * (255 - front.back()) / 255;
  const int alpha = front.back() + base;
  SkinPixel result{};
  if (alpha > 0) {
    for (std::size_t channel = 0; channel < 3; ++channel) {
      result.at(channel) = ((front.at(channel) * front.back()) + (back.at(channel) * base)) / alpha;
    }
  }

  result.back() = alpha;
  return result;
}

inline glacier::Image windowPreview(const glacier::Image& sheet, const std::array<int, 3>& tone, bool mz) {
  constexpr std::size_t side = 96;
  constexpr std::size_t border = 24;
  constexpr std::size_t inset = 4;
  constexpr std::size_t interior = side - (2 * inset);
  const auto pixels = sheet.rgba8();
  const auto stride = static_cast<std::size_t>(sheet.width()) * 4;
  const bool valid = sheet.width() >= side && sheet.height() >= side * 2 && pixels.size() >= stride * side * 2;
  const bool framed = valid && sheet.width() >= side * 2;
  const auto sample = [pixels, stride](std::size_t sourceX, std::size_t sourceY) {
    const auto rgba = pixels.subspan((sourceY * stride) + (sourceX * 4), 4);
    return SkinPixel{rgba.front(), rgba.subspan(1).front(), rgba.subspan(2).front(), rgba.back()};
  };

  const auto stretch = [mz](std::size_t offset) {
    return ((2 * offset) + 1) * (mz ? side - 1 : side) / (2 * interior);
  };

  std::vector<std::uint8_t> data;
  data.reserve(side * side * 4);
  for (std::size_t row = 0; row < side; ++row) {
    for (std::size_t col = 0; col < side; ++col) {
      SkinPixel pixel{};
      if (!framed || (row >= inset && col >= inset && row < side - inset && col < side - inset)) {
        const auto sourceX = framed ? col - inset : col;
        const auto sourceY = framed ? row - inset : row;
        pixel = valid ? blendSkin(sample(framed ? stretch(sourceX) : sourceX, framed ? stretch(sourceY) : sourceY), sample(sourceX, side + sourceY)) : SkinPixel{128, 128, 128, 255};
        for (std::size_t channel = 0; channel < tone.size(); ++channel) {
          pixel.at(channel) = glacier::util::clamp(pixel.at(channel) + tone.at(channel), 0, 255);
        }
      }

      // At native size all eight frame pieces line up. The center holds scroll arrows.
      if (framed && (col < border || row < border || col >= side - border || row >= side - border)) {
        pixel = blendSkin(pixel, sample(side + col, row));
      }

      for (const int component : pixel) {
        data.push_back(static_cast<std::uint8_t>(component));
      }
    }
  }

  return glacier::Image::fromRGBA8(side, side, data);
}
} // namespace editor

#endif
