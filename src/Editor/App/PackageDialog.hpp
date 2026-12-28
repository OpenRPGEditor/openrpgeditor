#ifndef ORE_PACKAGE_DIALOG_HPP
#define ORE_PACKAGE_DIALOG_HPP

#include "Editor/App/PackageController.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include <array>
#include <filesystem>
#include <string>

namespace editor {
class PackageDialog final : public glacier::Dialog {
public:
  PackageDialog();
  bool open(const std::filesystem::path& project, int page = 0);

  bool ready() const {
    return m_ready;
  }

  const std::string& error() const {
    return m_controller.error();
  }

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void populate();
  bool collect();
  bool modified() const;
  void switchPage(int page);
  void save(bool close);
  static constexpr int JSON_PAGE = 3;
  [[nodiscard]] PackageController::Values values() const;
  PackageController m_controller;
  glacier::JsonLayout* m_frame{};
  glacier::TabWidget* m_tabs{};
  std::array<glacier::JsonLayout, 3> m_forms;
  glacier::ScriptEditor m_json;
  glacier::Label* m_status{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  bool m_ready{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor

#endif
