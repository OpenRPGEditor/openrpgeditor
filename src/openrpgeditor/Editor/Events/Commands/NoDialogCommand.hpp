#pragma once

#include "Editor/Events/Commands/IEventDialogController.hpp"

#include <memory>

/**
 * The dialog of a command that has nothing to set, like Abort Battle or Game Over. Choosing it adds the command
 * straight away, as the MV editor does: it's confirmed as soon as it's opened, without drawing anything.
 */
template <typename Command>
struct NoDialogCommand : IEventDialogController {
  explicit NoDialogCommand(const std::string& name, const std::shared_ptr<Command>& command = nullptr)
  : IEventDialogController(name)
  , m_command(command ? command : std::make_shared<Command>()) {}

  std::tuple<bool, bool> draw() override {
    if (isOpen()) {
      setOpen(false);
      m_confirmed = true;
    }
    return {!m_open, m_confirmed};
  }

  std::shared_ptr<IEventCommand> getCommand() override { return m_command; }

protected:
  std::shared_ptr<Command> m_command;
};
