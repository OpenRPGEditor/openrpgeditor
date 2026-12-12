#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeNickname.hpp"
#include "Database/EventCommands/Wait.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_Wait : EventCommandDialog<WaitCommand> {
  Dialog_Wait() = delete;
  explicit Dialog_Wait(const std::string& name, const std::shared_ptr<WaitCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "Wait", 29, 5) {
    m_durationGroup.setup(m_command->duration);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup{false, 999};
};