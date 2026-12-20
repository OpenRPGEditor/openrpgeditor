#include "Editor/Widgets/HeaderedGroupBox.hpp"
#include "glacier/util/Utilities.hpp"

namespace editor {
using namespace glacier;
namespace {
constexpr float HeaderHeight = 22.f;
constexpr float Padding = 6.f;
} // namespace

Rect HeaderedGroupBox::contentsRect() const noexcept { return util::rectInset(geometry(), {Padding, title().empty() ? Padding : HeaderHeight + Padding, Padding, Padding}); }

Size HeaderedGroupBox::sizeHint() const {
  auto inner = Widget::sizeHint();
  inner.width = util::max(inner.width + 2 * Padding, measureDefaultText(title()).width + 6 * Padding);
  inner.height += 2 * Padding + (title().empty() ? 0.f : HeaderHeight);
  return inner.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void HeaderedGroupBox::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& g = geometry();
  const auto& colors = theme.palette;
  const auto& metrics = theme.metrics;
  const float offset = title().empty() ? 0.f : HeaderHeight / 2;
  auto body = util::rectInset(g, {0, offset, 0, 0});
  renderer.drawRect(body, colors.surface, colors.border, metrics.cornerRadius, metrics.borderWidth);
  if (title().empty() || g.width < 4 * Padding)
    return;
  const auto size = renderer.measureText(title());
  const Rect header{g.x + Padding, g.y, util::min(size.width + 2 * Padding, g.width - 2 * Padding), HeaderHeight};
  renderer.drawRect(header, colors.windowBg, colors.border, metrics.cornerRadius, metrics.borderWidth);
  renderer.pushClipRect(header);
  renderer.drawText({header.x + Padding, header.y + (HeaderHeight - size.height) / 2}, title(), colors.textPrimary);
  renderer.popClipRect();
}
} // namespace editor
