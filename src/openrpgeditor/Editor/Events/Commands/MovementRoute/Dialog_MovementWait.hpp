#pragma once
#include "Database/EventCommands/MovementRoute/Wait.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_MovementWait : EventCommandDialog<MovementWaitCommand> {
  explicit Dialog_MovementWait(const std::string& name, const std::shared_ptr<MovementWaitCommand>& command = nullptr)
  : EventCommandDialog(name, command, "MovementWait", 29, 4) {
    m_durationGroup.setup(m_command->duration);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup{false, 253};
};
