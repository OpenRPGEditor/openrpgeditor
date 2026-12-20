#pragma once

#include "glacier/Glacier.hpp"

namespace editor {
class MapViewport {
public:
  void layout(glacier::Rect frame, float width, float height) {
    constexpr float bar = 14.f;
    const bool needX = width > frame.width || (height > frame.height && width > frame.width - bar);
    const bool needY = height > frame.height || (needX && height > frame.height - bar);
    m_view = {frame.x, frame.y, glacier::util::max(0.f, frame.width - (needY ? bar : 0.f)), glacier::util::max(0.f, frame.height - (needX ? bar : 0.f))};
    m_x.setGeometry({frame.x, m_view.bottom(), m_view.width, bar});
    m_y.setGeometry({m_view.right(), frame.y, bar, m_view.height});
    m_x.setRange(0, glacier::util::max(0.f, width - m_view.width));
    m_y.setRange(0, glacier::util::max(0.f, height - m_view.height));
    m_x.setPageStep(m_view.width);
    m_y.setPageStep(m_view.height);
  }

  void scrollTo(float x, float y) {
    m_x.setValue(x);
    m_y.setValue(y);
  }

  [[nodiscard]] glacier::Vec2 origin() const { return {m_view.x - m_x.value(), m_view.y - m_y.value()}; }
  [[nodiscard]] glacier::Rect view() const { return m_view; }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 pointer) {
    using enum glacier::render::InputEventType;
    if (event.type == MouseWheel && m_view.contains(pointer)) {
      scrollTo(m_x.value() - (event.shift ? event.y : event.x) * 48, m_y.value() - (event.shift ? 0 : event.y) * 48);
      return true;
    }
    if (m_drag && (event.type == FocusLost || event.type == MouseUp || event.type == KeyEscape)) {
      m_drag->setPressed(false);
      m_drag = nullptr;
      return true;
    }
    const glacier::Vec2 pos{event.x, event.y};
    if (event.type == MouseMove && m_drag) {
      m_drag->setValueFromPoint({pos.x + m_offset.x, pos.y + m_offset.y});
      return true;
    }
    for (auto* bar : {&m_x, &m_y}) {
      if (bar->maximum() <= 0)
        continue;
      const bool inside = bar->geometry().contains(pos);
      if (event.type == MouseMove)
        bar->setHovered(inside);
      if (event.type == MouseDown && event.button == 1 && inside) {
        m_drag = bar;
        m_drag->setPressed(true);
        const auto thumb = bar->thumbRect();
        m_offset = {};
        if (thumb.contains(pos))
          m_offset = {thumb.x + thumb.width / 2 - pos.x, thumb.y + thumb.height / 2 - pos.y};
        else
          bar->setValueFromPoint(pos);
        return true;
      }
    }
    return false;
  }

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    for (auto* bar : {&m_x, &m_y})
      if (bar->maximum() > 0)
        bar->render(renderer, theme);
  }

private:
  glacier::ScrollBar m_x{glacier::Orientation::Horizontal};
  glacier::ScrollBar m_y;
  glacier::ScrollBar* m_drag{};
  glacier::Vec2 m_offset{};
  glacier::Rect m_view{};
};
} // namespace editor
