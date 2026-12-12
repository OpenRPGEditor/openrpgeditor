#pragma once
#include "Database/EventCommands/ChangeEnemyMP.hpp"
#include "Database/Troops.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Dialog_ChangeEnemyMP : EventCommandDialog<ChangeEnemyMPCommand> {
  Dialog_ChangeEnemyMP() = delete;
  explicit Dialog_ChangeEnemyMP(const std::string& name, const std::shared_ptr<ChangeEnemyMPCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyMP", 29, 10)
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
  OperandGroup m_operandGroup;
  int m_troopId{0};
  TroopMemberBox m_enemyBox;
};