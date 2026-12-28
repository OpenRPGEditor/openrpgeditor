#ifndef ORE_PARAMETER_GRAPH_BUTTON_HPP
#define ORE_PARAMETER_GRAPH_BUTTON_HPP

#include "Database/ClassCurves.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cstddef>
#include <utility>

namespace editor {
class ParameterGraphButton final : public glacier::PushButton {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "ParameterGraphButton", .category = "Database", .baseClass = "PushButton", .customRendering = true};

  explicit ParameterGraphButton(glacier::Widget* parent = nullptr)
  : PushButton({}, parent) {
    setTextAlignment(glacier::Alignment::Center, glacier::Alignment::Leading);
  }

  [[nodiscard]] glacier::Size sizeHint() const override {
    // A translated caption must not change the scale of one graph relative to its neighbours.
    return {.width = 74, .height = 74};
  }

  void setCurve(const rpgm::curves::Levels& levels, int limit, glacier::Color color) {
    m_levels = levels;
    m_limit = limit;
    m_color = color;
  }

  static void drawCurve(glacier::render::Renderer& renderer, glacier::Rect bounds, const glacier::Theme& theme, const rpgm::curves::Levels& curve, int limit, glacier::Color color, int position = -1) {
    if (bounds.width <= 0 || bounds.height <= 0 || limit <= 0) {
      return;
    }

    renderer.pushClipRect(bounds);
    renderer.drawRectFilled(bounds, theme.palette.windowBg, 3);
    const float step = bounds.width / curve.size();
    glacier::Color shade = color;
    shade.a = .42F;
    glacier::Vec2 previous{};
    for (std::size_t i = 0; i < curve.size(); ++i) {
      const float height = bounds.height * glacier::util::clamp(static_cast<float>(curve.at(i)) / static_cast<float>(limit), 0.F, 1.F);
      const glacier::Vec2 point{.x = bounds.x + (step * (static_cast<float>(i) + .5F)), .y = bounds.bottom() - height};
      renderer.drawRectFilled({.x = point.x - (step * .5F), .y = point.y, .width = step, .height = height}, shade);
      if (i != 0) {
        renderer.drawLine(previous, point, color, 1.5F);
      }

      if (std::cmp_equal(i, position)) {
        renderer.drawLine({.x = point.x, .y = bounds.y}, {.x = point.x, .y = bounds.bottom()}, theme.palette.textPrimary);
      }

      previous = point;
    }

    renderer.popClipRect();
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    glacier::PushButton::paint(renderer, theme);
    drawCurve(renderer, geometry().inset({.left = 5, .top = 25, .right = 5, .bottom = 5}), theme, m_levels, m_limit, m_color);
  }

private:
  rpgm::curves::Levels m_levels{};
  int m_limit{1};
  glacier::Color m_color{};
};
} // namespace editor

#endif
