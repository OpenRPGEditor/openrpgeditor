#pragma once
#include "Database/EventCommands/SetWeatherEffect.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

struct Dialog_SetWeatherEffect : EventCommandDialog<SetWeatherEffectCommand> {
  Dialog_SetWeatherEffect() = delete;
  explicit Dialog_SetWeatherEffect(const std::string& name, const std::shared_ptr<SetWeatherEffectCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SetWeatherEffect", 50, 8, ImGuiWindowFlags_NoResize) {
    m_effect = static_cast<int>(m_command->effect);
    m_power = m_command->power;
    m_durationGroup.setup(m_command->duration, m_command->waitForCompletion);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  DurationGroup m_durationGroup;
  int m_effect;
  int m_power;
};