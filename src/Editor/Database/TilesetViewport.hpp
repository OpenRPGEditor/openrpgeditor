#ifndef ORE_EDITOR_DATABASE_TILESET_VIEWPORT_HPP
#define ORE_EDITOR_DATABASE_TILESET_VIEWPORT_HPP

#include "glacier/core/Keyboard.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include <cmath>
#include <initializer_list>

namespace editor {
// The scrollbars store fractional tile offsets. Resizing the database or
// changing DPI preserves the first visible row and column.
class TilesetViewport {
public:
  static constexpr int COLUMNS = 8;
  static constexpr int FIT = 4;
  static constexpr int MAX_STEP = 16;

  TilesetViewport() {
    // Atlas columns stay physical, even when the vertical rail moves left.
    m_horizontal.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
    layout({}, 0);
  }

  [[nodiscard]] float cell() const {
    return m_cell;
  }

  [[nodiscard]] float left() const {
    return m_grid.x - (m_horizontal.value() * cell());
  }

  [[nodiscard]] float top() const {
    return m_grid.y - (m_vertical.value() * cell());
  }

  [[nodiscard]] int firstRow() const {
    return static_cast<int>(m_vertical.value());
  }

  [[nodiscard]] int percent() const {
    return m_step * 25;
  }

  [[nodiscard]] glacier::Vec2 tile(glacier::Vec2 point) const {
    return {.x = (point.x - left()) / cell(), .y = (point.y - top()) / cell()};
  }

  [[nodiscard]] glacier::Rect grid() const {
    return m_grid;
  }

  [[nodiscard]] const glacier::ScrollBar& horizontal() const {
    return m_horizontal;
  }

  [[nodiscard]] const glacier::ScrollBar& vertical() const {
    return m_vertical;
  }

  void layout(glacier::Rect area, int rows, bool rtl = false) {
    if (m_rtl != rtl || m_rows != rows) {
      cancelDrag();
    }

    m_area = area;
    m_rows = rows;
    m_rtl = rtl;
    layoutBars();
  }

  void resetPage() {
    cancelDrag();
    m_horizontal.setValue(0);
    m_vertical.setValue(0);
    m_wheel = 0;
  }

  void scroll(float columns, float rows) {
    m_horizontal.setValue(m_horizontal.value() + columns);
    m_vertical.setValue(m_vertical.value() + rows);
  }

  void renderBars(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    m_horizontal.render(renderer, theme);
    m_vertical.render(renderer, theme);
  }

  void cancelDrag() {
    for (auto* bar : {&m_horizontal, &m_vertical}) {
      bar->setHovered(false);
      bar->setPressed(false);
    }
  }

  bool handleBar(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    const bool captured = dragging();
    if (event.type == FocusLost || event.type == KeyEscape) {
      m_wheel = 0;
      cancelDrag();
      return captured && event.type == KeyEscape;
    }

    if (event.type == MouseLeave) {
      m_wheel = 0;
      m_horizontal.setHovered(false);
      m_vertical.setHovered(false);
      return false;
    }

    if (event.type != MouseDown && event.type != MouseMove && event.type != MouseUp) {
      return false;
    }

    const glacier::Vec2 point{.x = event.x, .y = event.y};
    for (auto* bar : {&m_horizontal, &m_vertical}) {
      bar->setHovered(bar->isVisible() && bar->geometry().contains(point));
    }

    if (captured) {
      auto& bar = m_horizontal.isPressed() ? m_horizontal : m_vertical;
      if (event.type == MouseMove && event.leftButtonHeld == false) {
        bar.setPressed(false);
      } else if (event.type == MouseMove || (event.type == MouseUp && event.button == 1)) {
        bar.setValueFromPoint(point + m_grab);
        bar.setPressed(event.type != MouseUp);
      }

      return true;
    }

    if (event.type != MouseDown || (!m_horizontal.isHovered() && !m_vertical.isHovered())) {
      return false;
    }

    if (event.button == 1) {
      auto& bar = m_horizontal.isHovered() ? m_horizontal : m_vertical;
      const auto thumb = bar.thumbRect();
      m_grab = thumb.contains(point) ? glacier::util::rectCenter(thumb) - point : glacier::Vec2{};
      bar.setPressed(true);
      if (!thumb.contains(point)) {
        bar.setValueFromPoint(point);
      }
    }

    return true;
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
    using enum glacier::render::InputEventType;
    if (!m_area.contains(cursor) || cell() < 1 || event.alt || event.altGr || event.meta) {
      return false;
    }

    if (dragging()) {
      return true;
    }

    if (event.type == MouseWheel) {
      if (!std::isfinite(event.x) || !std::isfinite(event.y)) {
        return false;
      }

      if (!event.control) {
        m_wheel = 0;
        const float horizontal = event.shift && event.x == 0 ? event.y : event.x;
        scroll(-horizontal * 2, event.shift ? 0 : -event.y * 2);
        return true;
      }

      m_wheel += glacier::util::clamp(event.y, -16.F, 16.F);
      const int steps = static_cast<int>(m_wheel);
      m_wheel -= static_cast<float>(steps);
      const int target = m_step + steps;
      if ((target >= MAX_STEP && m_wheel > 0) || (target <= 1 && m_wheel < 0)) {
        m_wheel = 0;
      }

      if (steps != 0) {
        zoom(cursor, target);
      }

      return true;
    }

    if (event.type != KeyInput || !event.control) {
      return false;
    }

    using glacier::Key;
    const auto key = event.key == Key::Unknown ? event.physicalKey : event.key;
    if (key == Key::Digit0 || key == Key::Minus || key == Key::Equal) {
      m_wheel = 0;
      zoom(cursor, key == Key::Digit0 ? FIT : m_step + (key == Key::Equal ? 1 : -1));
      return true;
    }

    return false;
  }

private:
  [[nodiscard]] bool dragging() const {
    return m_horizontal.isPressed() || m_vertical.isPressed();
  }

  void zoom(glacier::Vec2 cursor, int step) {
    const auto anchor = tile(cursor);
    m_step = glacier::util::clamp(step, 1, MAX_STEP);
    layoutBars();
    if (cell() >= 1) {
      const auto next = tile(cursor);
      scroll(anchor.x - next.x, anchor.y - next.y);
    }
  }

  static void configure(glacier::ScrollBar& bar, glacier::Rect bounds, float count, float page) {
    bar.setGeometry(bounds);
    bar.setPageStep(page);
    bar.setRange(0, count - page);
    if (!bar.isVisible()) {
      bar.setPressed(false);
      bar.setHovered(false);
    }
  }

  void layoutBars() {
    m_grid = m_area;
    const float scale = static_cast<float>(m_step) / (COLUMNS * FIT);
    const auto rows = static_cast<float>(m_rows);
    m_cell = m_area.width * scale;
    if (m_rows <= 0 || m_area.width < 1 || m_area.height < 1 || m_cell < 1) {
      configure(m_horizontal, {}, 0, 0);
      configure(m_vertical, {}, 0, 0);
      return;
    }

    if (m_step > FIT) {
      m_grid.height -= glacier::util::min(m_horizontal.sizeHint().height, m_grid.height * .25F);
    }

    const float width = glacier::util::min(m_vertical.sizeHint().width, m_grid.width * .25F);
    const float reduced = (m_grid.width - width) * scale;
    if (rows * reduced > m_grid.height) {
      m_grid.width -= width;
      if (m_rtl) {
        m_grid.x += width;
      }

      m_cell = reduced;
    } else if (rows * m_cell > m_grid.height) {
      // A vertical bar would itself shrink the rows enough to hide it.
      m_cell = m_grid.height / rows;
    }

    const float horizontalPage = m_grid.width / m_cell;
    const float verticalPage = m_grid.height / m_cell;
    configure(m_horizontal, {.x = m_grid.x, .y = m_grid.bottom(), .width = m_grid.width, .height = m_area.height - m_grid.height}, COLUMNS, m_step > FIT ? horizontalPage : COLUMNS);
    configure(m_vertical, {.x = m_rtl ? m_area.x : m_grid.right(), .y = m_grid.y, .width = m_area.width - m_grid.width, .height = m_grid.height}, rows,
              m_grid.width < m_area.width ? verticalPage : rows);
  }

  glacier::Rect m_area{};
  glacier::Rect m_grid{};
  glacier::ScrollBar m_horizontal{glacier::Orientation::Horizontal};
  glacier::ScrollBar m_vertical;
  glacier::Vec2 m_grab{};
  float m_cell{};
  int m_rows{};
  int m_step{FIT};
  float m_wheel{};
  bool m_rtl{};
};
} // namespace editor

#endif
