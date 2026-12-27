#ifndef ORE_WIDGETS_FORM_INPUT_PRIV_HPP
#define ORE_WIDGETS_FORM_INPUT_PRIV_HPP

#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include <initializer_list>

namespace editor {
// Let the layout capture action buttons. Sheet regions, lists and dials
// have their own pointer gestures and must receive the rest of the stream.
inline bool handleFormButton(glacier::JsonLayout& form, const glacier::render::InputEvent& event, std::initializer_list<glacier::AbstractButton*> buttons) {
  using enum glacier::render::InputEventType;
  const bool press = event.type == MouseDown && event.button == 1;
  const bool release = event.type == MouseUp && event.button == 1;
  const bool lost = (event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false;
  if (!press && !release && !lost && event.type != FocusLost && event.type != KeyEscape) {
    return false;
  }

  for (const auto* button : buttons) {
    if (button->isPressed()) {
      if (release) {
        return form.handleEvent(event);
      }

      form.handleEvent({.type = FocusLost});
      break;
    }
  }

  if (press) {
    const auto* hit = form.widgetAt({.x = event.x, .y = event.y});
    for (const auto* button : buttons) {
      if (button == hit && button->isEnabled()) {
        return form.handleEvent(event);
      }
    }
  }

  return false;
}
} // namespace editor

#endif
