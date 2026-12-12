#pragma once
#include "Database/EventCommands/InputNumber.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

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