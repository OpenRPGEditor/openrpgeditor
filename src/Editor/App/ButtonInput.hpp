#pragma once

#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"

namespace editor {
inline bool handleButton(glacier::AbstractButton& button, const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (event.type == MouseLeave || event.type == FocusLost || event.type == KeyEscape) {
    button.setPressed(false);
    button.setHovered(false);
    return false;
  }

  const bool hit = button.isEnabled() && button.isVisible() && button.geometry().contains({event.x, event.y});
  if (event.type == MouseMove) {
    button.setHovered(hit);
    if (event.leftButtonHeld == false) {
      button.setPressed(false);
    }
  }

  if (event.button != 1) {
    return false;
  }

  if (event.type == MouseDown && hit) {
    button.setPressed(true);
    return true;
  }

  if (event.type == MouseUp && button.isPressed()) {
    button.setPressed(false);
    button.setHovered(hit);
    if (hit) {
      button.click();
    }

    return true;
  }

  return false;
}
} // namespace editor
