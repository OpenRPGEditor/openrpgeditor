#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/RecoverAll.hpp"

struct Dialog_RecoverAll : EventCommandDialog<RecoverAllCommand> {
  Dialog_RecoverAll() = delete;
  explicit Dialog_RecoverAll(const std::string& name, const std::shared_ptr<RecoverAllCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "RecoverAll", 29, 6) {
    m_actor = m_command->value;
    m_variable = m_command->value;
    m_source = static_cast<int>(m_command->comparison);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_actor;
  int m_variable;
  int m_source;

  std::optional<ActorPicker> m_actorPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};