#pragma once

#include "glacier/Glacier.hpp"

namespace editor {

// Secondary tools follow the main window's scale and lifetime. They never
// register with the dock manager, so dragging their title cannot redock them.
class ToolWindow {
public:
  ToolWindow(glacier::dock::WindowManager& manager, std::string title, unsigned width, unsigned height)
  : m_manager(manager)
  , m_desc{.title = std::move(title), .width = width, .height = height} {}

  bool open() {
    if (!m_window) {
      m_window = m_manager.createWindow(m_desc);
    }

    if (m_window) {
      m_window->setVisible(true);
    }

    return m_window != nullptr;
  }

  void setModified(bool modified) {
    if (!m_window || m_modified == modified) {
      return;
    }

    m_modified = modified;
    m_window->setTitle(m_desc.title + (modified ? " *" : ""));
  }

  void close() {
    m_modified = false;
    if (m_window) {
      m_manager.removeWindow(std::exchange(m_window, nullptr));
    }
  }

  glacier::render::RenderWindow* window() const {
    return m_window;
  }

  void syncScale(glacier::render::Renderer& renderer) {
    if (m_window && m_window->userScale() != renderer.window().userScale()) {
      m_window->setUserScale(renderer.window().userScale());
    }
  }

  bool isOpen() const {
    return m_window != nullptr;
  }

  template <class Control>
  void update(glacier::render::Renderer& renderer, const glacier::Theme& theme, Control& control) {
    if (!m_window) {
      return;
    }

    using enum glacier::render::InputEventType;
    if (!m_window->isOpen()) {
      return close();
    }

    syncScale(renderer);
    const auto& metrics = m_window->displayMetrics();
    control.setGeometry({8, 8, glacier::util::max(1.f, metrics.logicalViewportWidth() - 16), glacier::util::max(1.f, metrics.logicalViewportHeight() - 16)});
    glacier::render::InputEvent event;
    while (m_window->pollEvent(event)) {
      if (event.type == Quit) {
        return close();
      }

      if constexpr (requires { control.handleEvent(event); }) {
        control.handleEvent(event);
      } else {
        if (event.type == MouseMove) {
          m_pointer = {event.x, event.y};
          control.handleMouseMove(m_pointer);
        } else if (event.type == MouseDown && event.button == 1) {
          control.handleClick({event.x, event.y});
        } else if (event.type == MouseWheel) {
          control.handleWheel(event.y, m_pointer);
        }
      }
    }

    if constexpr (requires { control.modified(); }) {
      setModified(control.modified());
    }

    renderer.beginFrame(*m_window, theme);
    control.render(renderer, theme);
    renderer.endFrame(*m_window);
  }

private:
  glacier::dock::WindowManager& m_manager;
  glacier::render::RenderWindowDesc m_desc;
  glacier::render::RenderWindow* m_window{};
  glacier::Vec2 m_pointer{};
  bool m_modified{};
};
} // namespace editor
