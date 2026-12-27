#include "Editor/Scripting/Plugins/ShaderImage.hpp"

#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <memory>

#include <cmath>
#include <utility>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::tr;

ShaderImage::ShaderImage(glacier::Widget* parent)
: Widget(parent, "ShaderImage") {
  setSizePolicy(glacier::SizePolicy::Expanding, glacier::SizePolicy::Expanding);
}

void ShaderImage::setImage(glacier::Image image) {
  m_source = std::move(image);
  m_result = m_source;
}

void ShaderImage::setFilter(std::shared_ptr<const render::ImageEffect> filter) {
  m_result = m_source.withEffect(std::move(filter));
}

void ShaderImage::setSplit(float split) noexcept {
  m_split = util::clamp(split, 0.F, 1.F);
}

glacier::Rect ShaderImage::imageRect() const {
  const auto frame = geometry().inset(glacier::Margins::uniform(5));
  if (frame.width <= 0 || frame.height <= 0 || m_source.isNull()) {
    return {};
  }

  const auto imageWidth = static_cast<float>(m_source.width());
  const auto imageHeight = static_cast<float>(m_source.height());
  const auto scale = util::min(frame.width / imageWidth, frame.height / imageHeight);
  const auto width = std::round(imageWidth * scale);
  const auto height = std::round(imageHeight * scale);
  return {.x = std::round(frame.x + ((frame.width - width) * .5F)), .y = std::round(frame.y + ((frame.height - height) * .5F)), .width = width, .height = height};
}

void ShaderImage::paint(render::Renderer& renderer, const glacier::Theme& theme) {
  renderer.drawRect(geometry(), theme.palette.base, theme.palette.border, 6, 1);
  const auto area = imageRect();
  if (area.width <= 0 || area.height <= 0) {
    renderer.drawCenteredText(geometry(), tr("Choose a PNG to preview the filter."), theme.palette.textSecondary);
    return;
  }

  const auto split = std::round(area.width * m_split);
  // Clip the two images independently. Drawing one on top of the other
  // would change the alpha of translucent edges.
  if (split > 0) {
    renderer.pushClipRect({.x = area.x, .y = area.y, .width = split, .height = area.height});
    renderer.drawImage(area, m_source);
    renderer.popClipRect();
  }

  if (split < area.width) {
    renderer.pushClipRect({.x = area.x + split, .y = area.y, .width = area.width - split, .height = area.height});
    renderer.drawImage(area, m_result);
    renderer.popClipRect();
  }

  if (split > 0 && split < area.width) {
    constexpr float handleWidth = 15.F;
    constexpr float handleHeight = 28.F;
    constexpr float gripHeight = 12.F;
    const auto divider = area.x + split;
    const auto center = area.y + (area.height / 2);
    const auto gripTop = center - (gripHeight / 2);
    renderer.drawRectFilled({.x = divider - 1, .y = area.y, .width = 3, .height = area.height}, theme.palette.base);
    renderer.drawRectFilled({.x = divider, .y = area.y, .width = 1, .height = area.height}, theme.palette.textPrimary);
    renderer.drawRect({.x = divider - ((handleWidth - 1) / 2), .y = center - (handleHeight / 2), .width = handleWidth, .height = handleHeight}, theme.palette.surface, theme.palette.textSecondary, 5,
                      1);
    renderer.drawRectFilled({.x = divider - 2, .y = gripTop, .width = 1, .height = gripHeight}, theme.palette.textPrimary);
    renderer.drawRectFilled({.x = divider + 2, .y = gripTop, .width = 1, .height = gripHeight}, theme.palette.textPrimary);
  }
}
} // namespace editor
