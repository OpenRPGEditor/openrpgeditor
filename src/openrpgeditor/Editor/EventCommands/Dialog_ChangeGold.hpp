#pragma once
#include "Database/EventCommands/ChangeGold.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ChangeGold : EventCommandDialog<ChangeGoldCommand> {
  Dialog_ChangeGold() = delete;
  explicit Dialog_ChangeGold(const std::string& name, const std::shared_ptr<ChangeGoldCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeGold", 29, 8) {
    m_operation = static_cast<int>(m_command->operation);
    m_operandSource = static_cast<int>(m_command->operandSource);
    m_constant = m_command->operand;
    m_variable = m_command->operand;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_operation;
  int m_operandSource;

  int m_constant;
  int m_variable;

  std::optional<VariableSwitchPicker> m_variablePicker;
};