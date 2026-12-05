#pragma once
#include "Database/EventCommands/InputNumber.hpp"
#include "Editor/CommonUI/GameObjectBox.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_InputNumber : EventCommandDialog<InputNumberCommand> {
  Dialog_InputNumber() = delete;
  explicit Dialog_InputNumber(const std::string& name, const std::shared_ptr<InputNumberCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "InputNumber", 30, 7) {
    m_variableBox.setup(m_command->variable);
    m_digits = m_command->digits;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  GameVariableBox m_variableBox;
  int m_digits;
};