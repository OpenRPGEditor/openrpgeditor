#pragma once
#include "Editor/Map/Checkerboard.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"

namespace editor {
// Image regions are normalized, so one sheet can be shared by many buttons.
class CheckerboardButton final : public glacier::PushButton {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "CheckerboardButton", .category = "Images", .baseClass = "PushButton", .customRendering = true};

  explicit CheckerboardButton(glacier::Widget* parent = nullptr)
  : PushButton({}, parent) {}

  void setImage(glacier::Image image, glacier::Rect source = {.width = 1, .height = 1}, float displayScale = 1.F) {
    m_image = std::move(image);
    m_source = source;
    m_displayScale = displayScale;
  }

  [[nodiscard]] const glacier::Image& image() const noexcept {
    return m_image;
  }

  [[nodiscard]] glacier::Rect source() const noexcept {
    return m_source;
  }

  [[nodiscard]] glacier::Size sizeHint() const override {
    return {96, 96};
  }

  // Allows a tile renderer or selection marker to draw inside the same clip.
  using Overlay = std::function<void(glacier::render::Renderer&, glacier::Rect)>;

  void setOverlay(Overlay overlay) {
    m_overlay = std::move(overlay);
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    glacier::PushButton::paint(renderer, theme);
    const auto bounds = geometry().inset(glacier::Margins::uniform(4));
    if (bounds.width <= 0 || bounds.height <= 0) {
      return;
    }

    renderer.pushClipRect(bounds);
    paintCheckerboard(renderer, bounds, bounds);
    const float w = m_image.width() * m_source.width;
    const float h = m_image.height() * m_source.height;
    if (!m_image.isNull() && w > 0 && h > 0) {
      const float scale = glacier::util::min(m_displayScale, glacier::util::min(bounds.width / w, bounds.height / h));
      renderer.drawImageRegion({bounds.x + (bounds.width - w * scale) / 2, bounds.y + (bounds.height - h * scale) / 2, w * scale, h * scale}, m_image, m_source, isEnabled() ? 1.f : .4f);
    }

    if (m_overlay) {
      m_overlay(renderer, bounds);
    }

    renderer.popClipRect();
  }

private:
  glacier::Image m_image;
  glacier::Rect m_source{0, 0, 1, 1};
  float m_displayScale{1.F};
  Overlay m_overlay;
};
} // namespace editor
