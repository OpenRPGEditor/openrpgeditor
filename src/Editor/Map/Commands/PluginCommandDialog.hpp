#ifndef ORE_PLUGIN_COMMAND_DIALOG_HPP
#define ORE_PLUGIN_COMMAND_DIALOG_HPP

#include "Editor/Map/Commands/PluginCommandController.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"

namespace editor {
class PluginCommandDialog final : public glacier::Dialog {
public:
  using Json = PluginCommandController::Json;
  using OpenEditor = PluginCommandController::OpenEditor;

  PluginCommandDialog();
  bool open(const Json& command, const OpenEditor& openEditor);

  [[nodiscard]] const Json& command() const {
    return m_controller.command();
  }

  [[nodiscard]] bool returningToStandard() const {
    return m_returning;
  }

  void setOpen(bool open) noexcept override {
    if (!open && m_form != nullptr) {
      m_form->cancelCommandEditor();
    }

    glacier::Dialog::setOpen(open);
  }

  glacier::Signal<> standardRequested;
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void placeControls();
  void showStandardEditor();
  void save();

  PluginCommandController m_controller;
  glacier::JsonLayout* m_shell{};
  glacier::Widget* m_body{};
  ore::script::PluginUi* m_form{};
  glacier::Label* m_status{};
  glacier::Widget* m_buttonRow{};
  glacier::PushButton* m_standard{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::ScopedConnection m_translation;
  float m_footerHeight{};
  bool m_returning{};
  bool m_ready{};
  bool m_rtl{};
};
} // namespace editor

#endif
