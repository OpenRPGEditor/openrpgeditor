#pragma once
#include "Database/EventCommands/MovementRoute/ChangeOpacity.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_MovementChangeOpacity : EventCommandDialog<MovementChangeOpacityCommand> {
  explicit Dialog_MovementChangeOpacity(const std::string& name, const std::shared_ptr<MovementChangeOpacityCommand>& command = nullptr)
  : EventCommandDialog(name, command, "MovementChangeOpacity", 20, 4) {
    m_opacity = m_command->opacity;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_opacity;
};
