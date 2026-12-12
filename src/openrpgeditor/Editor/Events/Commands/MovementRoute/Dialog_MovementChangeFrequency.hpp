#pragma once
#include "Database/EventCommands/MovementRoute/Frequency.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_MovementChangeFrequency : EventCommandDialog<MovementFrequencyCommand> {
  explicit Dialog_MovementChangeFrequency(const std::string& name, const std::shared_ptr<MovementFrequencyCommand>& command = nullptr)
  : EventCommandDialog(name, command, "MovementChangeFrequency", 20, 4) {
    m_frequency = m_command->frequency;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_frequency;
};
