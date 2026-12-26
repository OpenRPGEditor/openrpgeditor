#ifndef ORE_EDITOR_DATABASE_TILESET_VIEWPORT_HPP
#define ORE_EDITOR_DATABASE_TILESET_VIEWPORT_HPP

#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <cmath>

namespace editor {
// Keep the offsets in tiles, so resizing the database or changing DPI does
// not change which row and column are at the top left.
class TilesetViewport {
public:
  static constexpr int COLUMNS = 8;
  static constexpr int FIT = 4;
  static constexpr int MAX_STEP = 16;

  [[nodiscard]] float cell() const {
    return m_grid.width * static_cast<float>(m_step) / (COLUMNS * FIT);
  }

  [[nodiscard]] float left() const {
    return m_grid.x - (m_offset.x * cell());
  }

  [[nodiscard]] float top() const {
    return m_grid.y - (m_offset.y * cell());
  }

  [[nodiscard]] int firstRow() const {
    return static_cast<int>(m_offset.y);
  }

  [[nodiscard]] int percent() const {
    return m_step * 25;
  }

  [[nodiscard]] glacier::Vec2 tile(glacier::Vec2 point) const {
    return {.x = (point.x - left()) / cell(), .y = (point.y - top()) / cell()};
  }

  void layout(glacier::Rect area, int rows) {
    m_grid = area;
    m_rows = rows;
    clamp();
  }

  void resetPage() {
    m_offset = {};
    m_wheel = 0;
  }

  void scroll(float columns, float rows) {
    m_offset.x += columns;
    m_offset.y += rows;
    clamp();
  }

  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
    using enum glacier::render::InputEventType;
    if (!m_grid.contains(cursor) || cell() < 1 || event.alt || event.altGr || event.meta) {
      return false;
    }

    if (event.type == MouseWheel) {
      if (!std::isfinite(event.x) || !std::isfinite(event.y)) {
        return false;
      }

      if (!event.control) {
        const float horizontal = event.shift && event.x == 0 ? event.y : event.x;
        scroll(-horizontal * 2, event.shift ? 0 : -event.y * 2);
        return true;
      }

      m_wheel += glacier::util::clamp(event.y, -16.F, 16.F);
      const int steps = static_cast<int>(m_wheel);
      m_wheel -= static_cast<float>(steps);
      zoom(cursor, m_step + steps);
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
  void zoom(glacier::Vec2 cursor, int step) {
    const auto anchor = tile(cursor);
    m_step = glacier::util::clamp(step, 1, MAX_STEP);
    const auto next = tile(cursor);
    scroll(anchor.x - next.x, anchor.y - next.y);
  }

  void clamp() {
    if (cell() < 1) {
      return;
    }

    m_offset.x = glacier::util::clamp(m_offset.x, 0.F, glacier::util::max(0.F, COLUMNS - (m_grid.width / cell())));
    m_offset.y = glacier::util::clamp(m_offset.y, 0.F, glacier::util::max(0.F, static_cast<float>(m_rows) - (m_grid.height / cell())));
  }

  glacier::Rect m_grid{};
  glacier::Vec2 m_offset{};
  int m_rows{};
  int m_step{FIT};
  float m_wheel{};
};
} // namespace editor

#endif
