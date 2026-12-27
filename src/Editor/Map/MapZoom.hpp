#ifndef ORE_EDITOR_MAP_MAP_ZOOM_HPP
#define ORE_EDITOR_MAP_MAP_ZOOM_HPP

#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include "glacier/util/Math.hpp"
#include <cmath>
#include <optional>

namespace editor {
// Store whole quarter steps. Keep precision from a trackpad between events.
class MapZoom {
public:
  static constexpr int MINIMUM = 1;
  static constexpr int ACTUAL = 4;
  static constexpr int MAXIMUM = 16;
  static constexpr int PERCENT_PER_STEP = 100 / ACTUAL;

  explicit MapZoom(int step = ACTUAL)
  : m_step(glacier::util::clamp(step, MINIMUM, MAXIMUM)) {}

  [[nodiscard]] int step() const {
    return m_step;
  }

  [[nodiscard]] float scale() const {
    return static_cast<float>(m_step) / static_cast<float>(ACTUAL);
  }

  [[nodiscard]] int percent() const {
    return m_step * PERCENT_PER_STEP;
  }

  void setStep(int step) {
    m_step = glacier::util::clamp(step, MINIMUM, MAXIMUM);
  }

  void clearWheel() {
    m_remainder = 0;
  }

  [[nodiscard]] int wheelTarget(float delta) {
    if (!std::isfinite(delta)) {
      return m_step;
    }

    m_remainder += glacier::util::clamp(delta, -static_cast<float>(MAXIMUM), static_cast<float>(MAXIMUM));
    const int whole = static_cast<int>(m_remainder);
    m_remainder -= static_cast<float>(whole);
    if ((m_step + whole >= MAXIMUM && m_remainder > 0) || (m_step + whole <= MINIMUM && m_remainder < 0)) {
      clearWheel();
    }

    return glacier::util::clamp(m_step + whole, MINIMUM, MAXIMUM);
  }

  [[nodiscard]] std::optional<int> shortcut(const glacier::render::InputEvent& event) const {
    if (event.type != glacier::render::InputEventType::KeyInput || !event.control || event.alt || event.meta || event.altGr) {
      return {};
    }

    using glacier::Key;
    switch (event.key == Key::Unknown ? event.physicalKey : event.key) {
    case Key::Equal:
      return glacier::util::min(m_step + 1, MAXIMUM);
    case Key::Minus:
      return glacier::util::max(m_step - 1, MINIMUM);
    case Key::Digit0:
      return ACTUAL;
    default:
      return {};
    }
  }

  // Keep the same point in the source beneath the cursor after scaling.
  [[nodiscard]] static glacier::Vec2 anchored(glacier::Vec2 origin, glacier::Vec2 cursor, float ratio) {
    return {.x = cursor.x + ((origin.x - cursor.x) * ratio), .y = cursor.y + ((origin.y - cursor.y) * ratio)};
  }

private:
  int m_step;
  float m_remainder{};
};
} // namespace editor

#endif
