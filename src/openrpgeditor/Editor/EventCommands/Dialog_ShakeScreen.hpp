#pragma once
#include "Database/EventCommands/ShakeScreen.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ShakeScreen : EventCommandDialog<ShakeScreenCommand> {
  Dialog_ShakeScreen() = delete;
  explicit Dialog_ShakeScreen(const std::string& name, const std::shared_ptr<ShakeScreenCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShakeScreen", 40, 7) {
    m_power = m_command->power;
    m_speed = m_command->speed;
    m_duration = m_command->duration;
    m_waitForCompletion = m_command->waitForCompletion;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_power;
  int m_speed;
  int m_duration;
  bool m_waitForCompletion;

  std::tuple<bool, bool> result;
};