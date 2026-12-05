#pragma once
#include "Database/EventCommands/ChangeEnemyState.hpp"
#include "Database/States.hpp"
#include "Editor/CommonUI/GameObjectBox.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"

struct Dialog_ChangeEnemyState : EventCommandDialog<ChangeEnemyStateCommand> {
  Dialog_ChangeEnemyState() = delete;
  explicit Dialog_ChangeEnemyState(const std::string& name, const std::shared_ptr<ChangeEnemyStateCommand>& cmd = nullptr, const int troopId = 0)
  : EventCommandDialog(name, cmd, "ChangeEnemyState", 29, 9)
  , m_troopId(troopId) {
    m_troopMemberSelection = m_command->troopMember;
    m_operationGroup.setup(static_cast<int>(m_command->troopMemberOp));
    m_stateBox.setup(m_command->state);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup{trNOOP("Add"), trNOOP("Remove")};
  int m_troopId;
  int m_troopMemberSelection;
  GameObjectBox<StatePicker> m_stateBox;
};