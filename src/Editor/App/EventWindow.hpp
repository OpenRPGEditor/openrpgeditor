#ifndef ORE_EVENT_WINDOW_HPP
#define ORE_EVENT_WINDOW_HPP

#include "Editor/App/ToolWindow.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventDialog.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/dock/WindowManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include <algorithm>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <vector>

namespace editor {
// Change hosts at a frame boundary so a button callback never destroys the
// window currently dispatching its input. Both hosts share the same draft.
class EventWindow final {
public:
  EventWindow(glacier::dock::WindowManager& windows, int id)
  : m_tool(windows, glacier::trFormat("Event {}", id), 1090, 850) {}

  void focus() {
    if (auto* window = m_tool.window()) {
      window->requestFocus();
    }
  }

  void update(glacier::render::Renderer& renderer, const glacier::Theme& theme, EventDialog& dialog, MoveRouteDialog& route, bool interrupted) {
    if (!dialog.isOpen() || !dialog.detached()) {
      m_tool.close();
      dialog.setDetached(false);
      return;
    }

    if (interrupted) {
      if (auto* window = m_tool.window()) {
        window->setVisible(false);
        m_hidden = true;
      }

      return;
    }

    if ((!m_tool.isOpen() || m_hidden) && !m_tool.open()) {
      dialog.setDetached(false);
      return;
    }

    m_hidden = false;
    m_tool.syncScale(renderer);
    auto* window = m_tool.window();
    if (!window->isOpen()) {
      cancel(dialog, route);
      return;
    }

    glacier::render::InputEvent event;
    while (window->pollEvent(event)) {
      if (event.type == glacier::render::InputEventType::Quit) {
        cancel(dialog, route);
        return;
      }

      const auto& metrics = window->displayMetrics();
      const glacier::Rect bounds{.x = 0, .y = 0, .width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
      if (route.isOpen()) {
        route.handle(event, bounds);
      } else {
        dialog.handle(event, bounds);
      }

      if (!dialog.isOpen() || !dialog.detached()) {
        m_tool.close();
        dialog.setDetached(false);
        return;
      }
    }

    renderer.beginFrame(*window, theme);
    dialog.render(renderer, theme);
    route.render(renderer, theme);
    renderer.endFrame(*window);
    m_tool.setModified(dialog.modified());
  }

private:
  void cancel(EventDialog& dialog, MoveRouteDialog& route) {
    if (route.isOpen()) {
      route.reject();
    }

    dialog.reject();
    dialog.setDetached(false);
    m_tool.close();
  }

  ToolWindow m_tool;
  bool m_hidden{};
};

class EventEditors final {
public:
  struct Session {
    Session(glacier::dock::WindowManager& windows, int eventId, MapState& map, bool mz)
    : id(eventId)
    , host(windows, eventId) {
      dialog.setTiles(&map.tiles);
      dialog.setRouteMap(&map);
      dialog.routeRequested.connect([this, &map, mz](nlohmann::ordered_json* page) {
        if (page == nullptr || !page->is_object()) {
          return;
        }

        routePage = page;
        route.setContext(&map, dialog.event(), *page);
        route.setMZ(mz);
        route.open(page->contains("moveRoute") ? page->at("moveRoute") : defaultEventPage().at("moveRoute"));
      });
      route.accepted.connect([this] {
        if (routePage != nullptr) {
          routePage->update(nlohmann::ordered_json{{"moveRoute", route.route()}});
        }
        routePage = nullptr;
      });
      route.rejected.connect([this] {
        routePage = nullptr;
      });
    }

    int id;
    EventWindow host;
    EventDialog dialog;
    MoveRouteDialog route;
    nlohmann::ordered_json* routePage{};
  };

  [[nodiscard]] Session* find(int id) const {
    for (const auto& session : m_sessions) {
      if (session->id == id && session->dialog.isOpen()) {
        return session.get();
      }
    }

    return nullptr;
  }

  [[nodiscard]] Session* embedded() const {
    for (const auto& session : m_sessions) {
      if (session->dialog.isOpen() && !session->dialog.detached()) {
        return session.get();
      }
    }

    return nullptr;
  }

  [[nodiscard]] bool isOpen() const {
    return std::ranges::any_of(m_sessions, [](const auto& session) {
      return session->dialog.isOpen();
    });
  }

  Session* create(glacier::dock::WindowManager& windows, int id, MapState& map, bool mz) {
    if (auto* existing = find(id)) {
      existing->host.focus();
      return nullptr;
    }

    auto& session = m_sessions.emplace_back(std::make_unique<Session>(windows, id, map, mz));
    session->dialog.setCommandFont(m_font);
    return session.get();
  }

  void refreshEventName(int id) {
    for (const auto& session : m_sessions) {
      if (session->dialog.isOpen()) {
        session->dialog.refreshEventName(id);
      }
    }
  }

  void setCommandFont(const glacier::FontDescriptor& font) {
    m_font = font;
    for (const auto& session : m_sessions) {
      session->dialog.setCommandFont(font);
    }
  }

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) const {
    if (auto* session = embedded()) {
      session->dialog.render(renderer, theme);
      session->route.render(renderer, theme);
    }
  }

  void update(glacier::render::Renderer& renderer, const glacier::Theme& theme, bool interrupted) {
    for (const auto& session : m_sessions) {
      session->host.update(renderer, theme, session->dialog, session->route, interrupted);
      if (!session->dialog.detached() && session->dialog.isOpen() && embedded() != session.get()) {
        session->dialog.setDetached(true);
      }
    }

    std::erase_if(m_sessions, [](const auto& session) {
      return !session->dialog.isOpen();
    });
  }

private:
  std::vector<std::unique_ptr<Session>> m_sessions;
  glacier::FontDescriptor m_font;
};
} // namespace editor

#endif
