#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace glacier {
class LayoutEditor;
}

namespace ore::script {
class Bindings;

// Each panel owns its script module and layout. Registered host objects must outlive the panel.
class PluginUi final : public glacier::Widget {
public:
  using RegisterBindings = std::function<void(Bindings&)>;

  explicit PluginUi(glacier::Widget* parent = nullptr);
  ~PluginUi() override;

  // Failed reloads leave the previous panel and its callbacks usable.
  bool loadScript(std::string_view source, const RegisterBindings& registerBindings = {});
  bool loadLayout(std::string_view json);
  bool handleEvent(const glacier::render::InputEvent& event);
  void setGeometry(const glacier::Rect& rect) override;

  // Leaving edit mode applies the design to the running plugin if it validates.
  bool setEditing(bool editing);
  [[nodiscard]] bool isEditing() const;
  [[nodiscard]] glacier::LayoutEditor& editor();
  [[nodiscard]] glacier::JsonLayout& view() const { return *m_view; }
  [[nodiscard]] std::string_view source() const;
  [[nodiscard]] glacier::DiagnosticBag& diagnostics() { return m_diagnostics; }

private:
  class Session;
  glacier::DiagnosticBag m_diagnostics;
  glacier::JsonLayout* m_view;
  glacier::LayoutEditor* m_editor{};
  std::string m_source;
  std::unique_ptr<Session> m_session;
  bool m_running{};
};
} // namespace ore::script
