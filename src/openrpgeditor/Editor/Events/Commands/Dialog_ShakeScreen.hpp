#pragma once
#include "Database/EventCommands/ShakeScreen.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_ShakeScreen : EventCommandDialog<ShakeScreenCommand> {
  Dialog_ShakeScreen() = delete;
  explicit Dialog_ShakeScreen(const std::string& name, const std::shared_ptr<ShakeScreenCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShakeScreen", 40, 7) {
    m_power = m_command->power;
    m_speed = m_command->speed;
    m_durationGroup.setup(m_command->duration, m_command->waitForCompletion);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup;
  int m_power;
  int m_speed;

  std::tuple<bool, bool> result;
};