#ifndef ORE_EDITOR_MAP_VIEWPORT_HPP
#define ORE_EDITOR_MAP_VIEWPORT_HPP

#include "glacier/core/Cursor.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"

#include <optional>

namespace editor {
class MapViewport final : private glacier::ScrollViewport {
public:
  using ScrollViewport::handle;
  using ScrollViewport::layout;
  using ScrollViewport::offset;
  using ScrollViewport::origin;

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    ScrollViewport::render(renderer, theme);
    if (m_grab) {
      renderer.requestCursor(glacier::Cursor::Shape::Crosshair);
    }
  }

  using ScrollViewport::scrollTo;
  using ScrollViewport::view;

  [[nodiscard]] bool dragging() const {
    return m_grab.has_value() || ScrollViewport::dragging();
  }

  // The grab belongs to the map, even if the pointer crosses another dock.
  bool pan(const glacier::render::InputEvent& event) {
    using Input = glacier::render::InputEventType;
    constexpr int middle = 2;
    const glacier::Vec2 point{.x = event.x, .y = event.y};
    if (!m_grab) {
      if (event.type != Input::MouseDown || event.button != middle || ScrollViewport::dragging() || !view().contains(point)) {
        return false;
      }

      m_grab = offset() + point;
      return true;
    }

    if (event.type == Input::FocusLost || event.type == Input::MouseLeave || event.type == Input::KeyEscape) {
      m_grab.reset();
      return false;
    }

    if (event.type == Input::MouseMove || (event.type == Input::MouseUp && event.button == middle)) {
      const auto target = *m_grab - point;
      scrollTo(target.x, target.y);
      if (event.type == Input::MouseUp) {
        m_grab.reset();
      }

      return true;
    }

    return event.type == Input::MouseDown || event.type == Input::MouseWheel;
  }

private:
  std::optional<glacier::Vec2> m_grab;
};
} // namespace editor

#endif
