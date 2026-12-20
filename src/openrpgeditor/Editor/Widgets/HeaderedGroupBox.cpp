#include "Editor/Widgets/HeaderedGroupBox.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/FocusChain.hpp"

namespace editor {
using namespace glacier;
namespace {
constexpr float HeaderHeight = 22.f;
constexpr float Padding = 6.f;
void clearInput(Widget& widget) {
  widget.setFocused(false);
  widget.setPressed(false);
  widget.setHovered(false);
  for (const auto& child : widget.children())
    if (auto* item = dynamic_cast<Widget*>(child.get()))
      clearInput(*item);
}
} // namespace

HeaderedGroupBox::HeaderedGroupBox(std::string title, Widget* parent)
: GroupBox(title, parent) {
  m_toggle = emplaceChild<CheckBox>(std::move(title));
  m_toggle->setIndicatorScale(.75f);
  m_toggle->setVisible(false);
  m_toggle->setChecked(true);
  m_toggle->toggled.connect([this](bool checked) {
    if (!checked)
      for (const auto& child : children())
        if (auto* item = dynamic_cast<Widget*>(child.get()); item && item != m_toggle)
          clearInput(*item);
    toggled.emit(checked);
  });
  m_toggle->clicked.connect([this] { clicked.emit(isChecked()); });
}

void HeaderedGroupBox::setTitle(std::string title) {
  GroupBox::setTitle(title);
  m_toggle->setText(std::move(title));
  setGeometry(geometry());
  updateGeometry();
}

void HeaderedGroupBox::setCheckable(bool enabled) {
  if (isCheckable() == enabled)
    return;
  clearInput(*m_toggle);
  m_toggle->setVisible(enabled);
  setGeometry(geometry());
  updateGeometry();
}

void HeaderedGroupBox::setChecked(bool checked) {
  if (isCheckable())
    m_toggle->setChecked(checked);
}

bool HeaderedGroupBox::allowsChildInput(const Widget& child) const noexcept { return &child == m_toggle || !isCheckable() || isChecked(); }

void HeaderedGroupBox::setGeometry(const Rect& rect) {
  GroupBox::setGeometry(rect);
  if (m_inlineWidth > 0 && isCheckable()) {
    m_toggle->setGeometry({rect.x + Padding, rect.y, m_inlineWidth - Padding, rect.height});
    return;
  }
  if (isCheckable())
    m_toggle->setGeometry({rect.x + 2 * Padding, rect.y, util::min(m_toggle->sizeHint().width, util::max(0.f, rect.width - 4 * Padding)), HeaderHeight});
}

bool HeaderedGroupBox::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isCheckable() || !isVisible() || !isEnabled() || event.type == FocusLost) {
    clearInput(*m_toggle);
    return false;
  }
  const bool hit = m_toggle->geometry().contains({event.x, event.y});
  if (event.type == MouseLeave || event.type == MouseMove) {
    m_toggle->setHovered(event.type == MouseMove && hit);
    if (event.leftButtonHeld == false)
      m_toggle->setPressed(false);
  } else if (event.type == MouseDown && event.button == 1 && hit) {
    FocusChain(*this).handleEvent(event);
    m_toggle->setPressed(true);
    return true;
  } else if (event.type == MouseUp && event.button == 1 && m_toggle->isPressed()) {
    m_toggle->setPressed(false);
    if (hit)
      m_toggle->click();
    return true;
  } else if (event.type == KeyEscape) {
    m_toggle->setPressed(false);
  } else if ((event.type == KeySpace || event.type == KeyEnter) && m_toggle->isFocused()) {
    m_toggle->click();
    return true;
  }
  return false;
}

Rect HeaderedGroupBox::contentsRect() const noexcept {
  if (m_inlineWidth > 0)
    return util::rectInset(geometry(), {m_inlineWidth, 1, 1, 1});
  return util::rectInset(geometry(), {Padding, hasHeader() ? HeaderHeight + Padding : Padding, Padding, Padding});
}

Size HeaderedGroupBox::sizeHint() const {
  auto inner = Widget::sizeHint();
  inner.width = util::max(inner.width + 2 * Padding, (isCheckable() ? m_toggle->sizeHint().width : measureDefaultText(title()).width) + 6 * Padding);
  inner.height += 2 * Padding + (!hasHeader() ? 0.f : HeaderHeight);
  return inner.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void HeaderedGroupBox::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& g = geometry();
  const auto& colors = theme.palette;
  const auto& metrics = theme.metrics;
  if (m_inlineWidth > 0) {
    renderer.drawRect(g, colors.windowBg, colors.border, metrics.cornerRadius, metrics.borderWidth);
    return;
  }
  const float offset = !hasHeader() ? 0.f : HeaderHeight / 2;
  auto body = util::rectInset(g, {0, offset, 0, 0});
  renderer.drawRect(body, colors.surface, colors.border, metrics.cornerRadius, metrics.borderWidth);
  if (!hasHeader() || g.width < 4 * Padding)
    return;
  const auto size = isCheckable() ? m_toggle->geometry().size() : renderer.measureText(title());
  const Rect header{g.x + Padding, g.y, util::min(size.width + 2 * Padding, g.width - 2 * Padding), HeaderHeight};
  renderer.drawRect(header, colors.windowBg, colors.border, metrics.cornerRadius, metrics.borderWidth);
  if (isCheckable())
    return;
  renderer.pushClipRect(header);
  renderer.drawText({header.x + Padding, header.y + (HeaderHeight - size.height) / 2}, title(), colors.textPrimary);
  renderer.popClipRect();
}
} // namespace editor
