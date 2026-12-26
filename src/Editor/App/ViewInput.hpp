#pragma once
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/views/TableView.hpp"

namespace editor {
// Wheel events carry deltas. Keep the last position in the host window's own coordinates.
struct ViewPointer {
  glacier::Vec2 position{.x = -1, .y = -1};

  void update(const glacier::render::InputEvent& event) {
    using enum glacier::render::InputEventType;
    if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
      position = {.x = event.x, .y = event.y};
    } else if (event.type == MouseLeave || event.type == FocusLost) {
      position = {.x = -1, .y = -1};
    }
  }
};

// Let every view see the release even if the pointer crosses another track.
// Passive motion must also reach the dialog so it can update the wheel target.
inline bool handleViewScrollBars(const glacier::render::InputEvent& event, std::initializer_list<glacier::TableView*> views) {
  using enum glacier::render::InputEventType;
  bool handled = false;
  for (auto* view : views) {
    handled |= view->handleScrollBarEvent(event);
  }

  return handled && (event.type != MouseMove || event.leftButtonHeld == true);
}
} // namespace editor
