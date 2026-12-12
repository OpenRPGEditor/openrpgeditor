#pragma once
#include "Database/EventCommands/MovementRoute/Jump.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_MovementJump : EventCommandDialog<MovementJumpCommand> {
  explicit Dialog_MovementJump(const std::string& name, const std::shared_ptr<MovementJumpCommand>& command = nullptr)
  : EventCommandDialog(name, command, "MovementJump", 30, 4) {
    m_x = m_command->x;
    m_y = m_command->y;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_x;
  int m_y;
};
