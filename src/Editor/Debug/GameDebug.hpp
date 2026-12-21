#pragma once

#include "Editor/App/ToolWindow.hpp"
#include <filesystem>
#include <memory>

namespace editor {
// The inspector belongs to this panel, independent of the host window's lifetime.
class GameDebugPanel final : public glacier::Widget {
public:
  GameDebugPanel();
  ~GameDebugPanel() override;
  void setProject(const std::filesystem::path& data);
  void attach(std::uint16_t port = 0);
  void detach();
  void poll();
  [[nodiscard]] bool isLive() const;
  void setGeometry(const glacier::Rect& rect) override;
  bool handleEvent(const glacier::render::InputEvent& event);

private:
  struct Impl;
  std::unique_ptr<Impl> m;
};

class GameDebug final {
public:
  explicit GameDebug(glacier::dock::WindowManager& windows);

  glacier::Action& gameDebuggerAction() noexcept {
    return m_action;
  }

  void addTo(glacier::Menu& menu) {
    menu.addAction(&m_action);
  }

  void setProject(const std::filesystem::path& data) {
    m_panel.setProject(data);
  }

  bool open(std::uint16_t port = 0);

  [[nodiscard]] bool isOpen() const {
    return m_window.isOpen();
  }

  void update(glacier::render::Renderer& renderer, const glacier::Theme& theme);

private:
  ToolWindow m_window;
  GameDebugPanel m_panel;
  glacier::Action m_action;
  glacier::ScopedConnection m_translation;
};
} // namespace editor
