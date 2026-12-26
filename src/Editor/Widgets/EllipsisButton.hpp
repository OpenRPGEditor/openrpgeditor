#pragma once
#include "glacier/widgets/containers/WidgetType.hpp"

#include "glacier/widgets/buttons/PushButton.hpp"

namespace editor {
// A reference picker is one button. Its value can be clipped independently of
// the trailing ellipsis, which remains visible even when no value is selected.
class EllipsisButton final : public glacier::PushButton {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "EllipsisButton", .category = "Input", .baseClass = "PushButton", .customRendering = true};

  explicit EllipsisButton(std::string text = {}, glacier::Widget* parent = nullptr)
  : PushButton(std::move(text), parent) {
    setTextAlignment(glacier::Alignment::Leading);
  }

  [[nodiscard]] glacier::Size sizeHint() const override {
    auto size = PushButton::sizeHint();
    size.width += captionSize("…").width + 4;
    return size.boundedTo(maximumSize());
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    const auto& p = theme.palette;
    const auto state = interactionState();
    const bool active = state == glacier::WidgetState::Active;
    const bool hover = state == glacier::WidgetState::Hover;
    const auto background = !isEnabled() ? p.windowBg : active ? p.accent : hover ? p.surfaceHover : p.surface;
    const auto border = active ? p.focusBorder.value_or(p.accentHover) : hover ? p.hoverBorder.value_or(p.accent) : p.border;
    const auto ink = !isEnabled() ? p.textDisabled : active ? p.accentText : p.buttonText.value_or(p.textPrimary);
    const auto style = animatedStyle(renderer, theme, styleType(), {ink, background, border, theme.metrics.borderWidth, theme.metrics.cornerRadius}, isFocused(), isChecked());
    renderer.drawRect(geometry(), style.background, style.border, style.radius, style.borderWidth);
    const auto mark = renderer.measureText("…").width;
    const float padding = glacier::util::clamp((geometry().width - mark) * .5f, 0.f, theme.metrics.framePaddingX);
    const auto inset = geometry().inset({padding, 0, padding, 0});
    auto value = text();
    if (value.ends_with("…")) {
      value.remove_suffix(std::string_view("…").size());
    }

    drawCaption(renderer, {inset.x, inset.y, inset.width - mark - 4, inset.height}, value, style.foreground, horizontalTextAlignment(), verticalTextAlignment());
    // Center the dots themselves, independent of the font baseline.
    const float diameter = glacier::util::clamp(mark / 6.f, 1.5f, 3.f);
    const float mid = inset.right() - mark * .5f;
    const float y = inset.y + (inset.height - diameter) * .5f;
    for (int dot = -1; dot <= 1; ++dot) {
      renderer.drawRectFilled({mid + dot * diameter * 1.8f - diameter * .5f, y, diameter, diameter}, style.foreground, diameter * .5f);
    }
  }
};
} // namespace editor
