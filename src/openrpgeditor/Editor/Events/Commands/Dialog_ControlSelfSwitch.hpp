#pragma once
#include "Database/EventCommands/ControlSelfSwitch.hpp"
#include "Database/States.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Dialog_ControlSelfSwitch : EventCommandDialog<ControlSelfSwitchCommand> {
  Dialog_ControlSelfSwitch() = delete;
  explicit Dialog_ControlSelfSwitch(const std::string& name, const std::shared_ptr<ControlSelfSwitchCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ControlSelfSwitch", 20, 8) {
    m_command.reset(new ControlSelfSwitchCommand());
    m_selfSw = m_command->selfSw;
    m_operationGroup.setup(static_cast<int>(m_command->turnOff));
  }

protected:
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup{trNOOP("ON"), trNOOP("OFF")};
  std::string m_selfSw; // A, B, C, D
};