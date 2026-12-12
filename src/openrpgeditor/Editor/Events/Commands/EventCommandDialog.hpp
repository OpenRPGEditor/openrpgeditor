#pragma once

#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Events/Commands/IEventDialogController.hpp"

#include <memory>

/**
 * Base for the dialogs that edit a single event command, modelled on the MV editor's EventCommandBase.
 *
 * The dialog box, its buttons and what happens when they're clicked are handled here. A command's dialog reads the
 * command in its constructor, draws its contents in drawContents() and writes them back to the command in save(),
 * which is only called when OK is clicked.
 */
template <typename Command>
class EventCommandDialog : public IEventDialogController {
public:
  std::tuple<bool, bool> draw() final {
    if (m_dialogBox.begin(m_dialogId, m_open)) {
      drawPickers();
      drawContents();
      drawButtonBoxAddons(m_dialogBox.beginButtonBox());
      if (const auto button = m_dialogBox.end(); button == ModalDialog::Button::Ok) {
        save();
        m_confirmed = true;
        setOpen(false);
      } else if (button == ModalDialog::Button::Cancel) {
        setOpen(false);
      }
    }
    return {!m_open, m_confirmed};
  }

  std::shared_ptr<IEventCommand> getCommand() override { return m_command; }

protected:
  /**
   * Edits @p command, or a new command if there isn't one. @p id, @p columns and @p rows are passed on to the
   * ModalDialog.
   */
  EventCommandDialog(const std::string& name, const std::shared_ptr<Command>& command, const std::string_view id, const float columns, const float rows,
                     const ImGuiWindowFlags flags = ModalDialog::DefaultFlags)
  : IEventDialogController(name)
  , m_command(command ? command : std::make_shared<Command>())
  , m_dialogBox(id, columns, rows, flags) {}

  /**
   * Draws the pickers the dialog has open. They're drawn before the contents so a selection made in one shows up in
   * the same frame.
   */
  virtual void drawPickers() {}
  virtual void drawContents() = 0;
  /**
   * Draws widgets to the left of the dialog's buttons, like the MV editor's DialogBoxAddon.
   */
  virtual void drawButtonBoxAddons(ImGui::HBoxLayout& layout) {}
  virtual void save() = 0;

  /**
   * Confirms the dialog as OK does, at the end of the frame, for contents that confirm it themselves.
   */
  void accept() { m_dialogBox.accept(); }
  // Enables or disables OK, for contents that can't make a valid command yet. Set it each frame, in drawContents().
  void setOkEnabled(const bool enabled) { m_dialogBox.setOkEnabled(enabled); }

  /**
   * The layout the contents are drawn in, only valid in drawContents().
   */
  ImGui::VBoxLayout& layout() { return m_dialogBox.layout(); }

  std::shared_ptr<Command> m_command;

private:
  ModalDialog m_dialogBox;
};
