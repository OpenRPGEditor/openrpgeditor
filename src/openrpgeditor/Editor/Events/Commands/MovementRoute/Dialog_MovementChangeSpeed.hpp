#pragma once
#include "Database/EventCommands/MovementRoute/Speed.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_MovementChangeSpeed : EventCommandDialog<MovementSpeedCommand> {
  explicit Dialog_MovementChangeSpeed(const std::string& name, const std::shared_ptr<MovementSpeedCommand>& command = nullptr)
  : EventCommandDialog(name, command, "MovementChangeSpeed", 20, 4) {
    m_speed = m_command->speed;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_speed;
};
