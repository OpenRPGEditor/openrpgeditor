#pragma once

#include "Editor/Events/Commands/IEventDialogController.hpp"

#include <memory>
#include <optional>

/**
 * The dialog of a command that's one choice from a list, like Common Event or a movement route's Switch ON: the
 * picker, with nothing around it. The choice is kept in the command's @p Selection.
 *
 * Subclasses pass the picker's arguments before its initial selection, which is taken from the command.
 */
template <typename Command, typename Picker, int Command::*Selection>
struct PickerCommandDialog : IEventDialogController {
  std::tuple<bool, bool> draw() override {
    if (m_picker) {
      if (const auto [closed, confirmed] = m_picker->draw(); closed) {
        if (confirmed) {
          (*m_command).*Selection = m_picker->selection();
        }
        // Closing the picker closes the dialog, chosen or not
        m_confirmed = confirmed;
        setOpen(false);
        m_picker.reset();
      }
    }
    return {!m_open, m_confirmed};
  }

  std::shared_ptr<IEventCommand> getCommand() override { return m_command; }

protected:
  template <typename... PickerArguments>
  PickerCommandDialog(const std::string& name, const std::shared_ptr<Command>& command, PickerArguments&&... pickerArguments)
  : IEventDialogController(name)
  , m_command(command ? command : std::make_shared<Command>()) {
    m_picker.emplace(std::forward<PickerArguments>(pickerArguments)..., (*m_command).*Selection);
    m_picker->setOpen(true);
  }

  std::shared_ptr<Command> m_command;

private:
  std::optional<Picker> m_picker;
};
