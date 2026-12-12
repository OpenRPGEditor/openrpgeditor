#pragma once
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeNickname.hpp"
#include "Database/EventCommands/ControlTimer.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Dialog_ControlTimer : EventCommandDialog<ControlTimerCommand> {
  Dialog_ControlTimer() = delete;
  explicit Dialog_ControlTimer(const std::string& name, const std::shared_ptr<ControlTimerCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ControlTimer", 24, 8, ImGuiWindowFlags_NoResize) {
    m_operationGroup.setup(static_cast<int>(m_command->control));
    m_minute = m_command->seconds / 60;
    m_second = m_command->seconds % 60;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup{trNOOP("Start"), trNOOP("Stop")};
  int m_minute = 0;
  int m_second;
};