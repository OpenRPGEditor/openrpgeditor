#pragma once

#include "glacier/Glacier.hpp"

namespace editor {
// The first twelve regions step around the hue circle in 30 degree increments.
// Zero clears a region and shows the checkerboard or map through a white wash.
[[nodiscard]] constexpr glacier::Color regionColor(int id) {
  constexpr std::array hues{0x9c2424, 0x9c6024, 0x9c9c24, 0x609c24, 0x249c24, 0x249c60, 0x249c9c, 0x24609c, 0x24249c, 0x60249c, 0x9c249c, 0x9c2460};
  if (id <= 0) {
    return glacier::Color::fromHex(0xffffff, 64.f / 255);
  }

  return glacier::Color::fromHex(hues[(id - 1) % hues.size()], 160.f / 255);
}

inline void paintRegion(glacier::render::Renderer& renderer, const glacier::Rect& box, int id, bool palette = false, std::optional<uint32_t> tint = {}) {
  auto color = regionColor(id);
  renderer.drawRectFilled(box, tint ? glacier::Color::fromHex(*tint, color.a) : color);
  if (id <= 0) {
    return;
  }

  if (palette) {
    renderer.drawRectBorder(box, glacier::Color::fromHex(0xffffff, 64.f / 255), 2);
  }

  const auto label = std::to_string(id);
  const auto size = renderer.measureText(label);
  if (size.width <= box.width && size.height <= box.height) {
    renderer.drawText(glacier::util::centerTextInRect(box, size, 0, 0), label, glacier::Color::fromHex(0xffffff));
  }
}
} // namespace editor
