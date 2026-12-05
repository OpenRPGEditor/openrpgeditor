#pragma once
#include "Database/EventCommands/ChangeEnemyTP.hpp"
#include "Database/Troops.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperandGroup.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"

struct Dialog_ChangeEnemyTP : EventCommandDialog<ChangeEnemyTPCommand> {
  Dialog_ChangeEnemyTP() = delete;
  explicit Dialog_ChangeEnemyTP(const std::string& name, const std::shared_ptr<ChangeEnemyTPCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyTP", 29, 10)
  , m_troopId(troopId) {
    m_troopMemberSelection = m_command->troopMember;
    m_operationGroup.setup(static_cast<int>(m_command->troopMemberOp));
    m_operandGroup.setup(m_command->quantitySource, m_command->quantity);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup{1, 100};
  int m_troopId;
  int m_troopMemberSelection;
};