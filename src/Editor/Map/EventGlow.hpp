#ifndef ORE_EDITOR_MAP_EVENT_GLOW_HPP
#define ORE_EDITOR_MAP_EVENT_GLOW_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"

#include <array>

namespace editor {
// Reuse the current frame, including its shader and bush opacity. Additive
// blending brightens the sprite without filling transparent sheet pixels.
inline void paintEventImage(glacier::render::Renderer& renderer, float glow, glacier::Rect target, const glacier::Image& sheet, glacier::Rect source, float opacity = 1.F) {
  renderer.drawImageRegion(target, sheet, source, opacity);
  if (glow <= 0.F || opacity <= 0.F || sheet.isNull()) {
    return;
  }

  const auto tint = glacier::Color::rgba(1.F, .85F, .65F, glow * opacity).toABGR32();
  using Vertex = glacier::render::Vertex2D;
  const auto point = [tint](float left, float top, float column, float row) {
    return Vertex{.position = {.x = left, .y = top}, .uv = {.x = column, .y = row}, .colorABGR = tint};
  };
  const std::array corners{
      point(target.x, target.y, source.x, source.y),
      point(target.right(), target.y, source.right(), source.y),
      point(target.right(), target.bottom(), source.right(), source.bottom()),
      point(target.x, target.bottom(), source.x, source.bottom()),
  };
  renderer.drawImageQuad(corners, sheet, glacier::render::BlendMode::Additive);
}
} // namespace editor

#endif
