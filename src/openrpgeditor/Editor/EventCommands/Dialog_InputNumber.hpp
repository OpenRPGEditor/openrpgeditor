#pragma once
#include "Database/EventCommands/InputNumber.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_InputNumber : EventCommandDialog<InputNumberCommand> {
  Dialog_InputNumber() = delete;
  explicit Dialog_InputNumber(const std::string& name, const std::shared_ptr<InputNumberCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "InputNumber", 30, 7) {
    m_variable = m_command->variable;
    m_digits = m_command->digits;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_variable;
  int m_digits;

  std::optional<VariableSwitchPicker> m_variablePicker;
};