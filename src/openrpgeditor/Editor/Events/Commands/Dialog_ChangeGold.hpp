#pragma once
#include "Database/EventCommands/ChangeGold.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Dialog_ChangeGold : EventCommandDialog<ChangeGoldCommand> {
  Dialog_ChangeGold() = delete;
  explicit Dialog_ChangeGold(const std::string& name, const std::shared_ptr<ChangeGoldCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeGold", 29, 8) {
    m_operationGroup.setup(static_cast<int>(m_command->operation));
    m_operandGroup.setup(m_command->operandSource, m_command->operand);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup{1, 9999999};
};