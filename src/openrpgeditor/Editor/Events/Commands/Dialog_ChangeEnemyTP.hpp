#pragma once
#include "Database/EventCommands/ChangeEnemyTP.hpp"
#include "Database/Troops.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Dialog_ChangeEnemyTP : EventCommandDialog<ChangeEnemyTPCommand> {
  Dialog_ChangeEnemyTP() = delete;
  explicit Dialog_ChangeEnemyTP(const std::string& name, const std::shared_ptr<ChangeEnemyTPCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyTP", 29, 10)
  , m_troopId(troopId) {
    m_enemyBox.setTroopId(m_troopId);
    m_enemyBox.setup(m_command->troopMember);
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
  TroopMemberBox m_enemyBox;
};